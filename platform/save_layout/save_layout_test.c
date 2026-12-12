/*
 * Tests the generated GBA <-> native save converter (save_layout_gen.c) on
 * the host. Compiled with pret's headers, so the native structs are the
 * compiler's own. Run: tools/save-layout/test.sh [retail .sav ...]
 *
 * Expected values come from outside the generator: the retail sector sizes,
 * pret's offset comments for the retail layout, and the game's own checksum
 * rules (src/save.c CalculateChecksum, src/berry.c GetEnigmaBerryChecksum).
 */
#include <stdio.h>
#include <stdlib.h>

#include "global.h"
#include "pokemon_storage_system.h"
#include "trainer_hill.h"
#include "ereader_helpers.h"
#include "save.h"
#include "extract_hall_of_fame.h"
#include "extract_recorded_battle.h"
#include "save_layout_gen.h"

static int sFailures;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        if (!(cond)) {                                                     \
            sFailures++;                                                   \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                    \
            printf(__VA_ARGS__);                                           \
            printf("\n");                                                  \
        }                                                                  \
    } while (0)

struct Root {
    const struct SaveLayoutPlan *plan;
    size_t nativeSize;
    void (*toGba)(const void *, uint8_t *);
    void (*fromGba)(const uint8_t *, void *);
    uint32_t zeroedPointerBytes; /* 4 per script pointer written as 0 */
};

#define ROOT(T, ptrBytes) {&gSaveLayoutPlan_##T, sizeof(struct T), SaveLayout_##T##_ToGba, SaveLayout_##T##_FromGba, ptrBytes}

static const struct Root sRoots[] = {
    ROOT(SaveBlock2, 0),
    ROOT(SaveBlock1, OBJECT_EVENT_TEMPLATES_COUNT * 4),
    ROOT(PokemonStorage, 0),
    ROOT(HallofFameTeam, 0),
    ROOT(TrainerHillChallenge, 0),
    ROOT(TrainerHillFloor, 0),
    ROOT(EReaderTrainerHillSet, 0),
    ROOT(RecordedBattleSave, 0),
};

static uint32_t sRng = 0x12345678;

static uint8_t RandomByte(void)
{
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return sRng >> 24;
}

static void FillRandom(void *p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        ((uint8_t *)p)[i] = RandomByte();
}

/* Retail Emerald: SaveBlock2 is sector 0 (3884 bytes), SaveBlock1 sectors 1-4
 * (3 x 3968 + 3848), PokemonStorage sectors 5-13 (8 x 3968 + 2000). */
static void TestGbaSizesAreRetail(void)
{
    CHECK(SAVE_LAYOUT_GBA_SIZE_SaveBlock2 == 3884, "SaveBlock2 GBA size %u", SAVE_LAYOUT_GBA_SIZE_SaveBlock2);
    CHECK(SAVE_LAYOUT_GBA_SIZE_SaveBlock1 == 3 * 3968 + 3848, "SaveBlock1 GBA size %u", SAVE_LAYOUT_GBA_SIZE_SaveBlock1);
    CHECK(SAVE_LAYOUT_GBA_SIZE_PokemonStorage == 8 * 3968 + 2000, "PokemonStorage GBA size %u",
          SAVE_LAYOUT_GBA_SIZE_PokemonStorage);
}

static void TestNativeSizesAreTheCompilers(void)
{
    for (size_t i = 0; i < ARRAY_COUNT(sRoots); i++)
        CHECK(sRoots[i].plan->nativeSize == sRoots[i].nativeSize, "%s: plan says %u native bytes, sizeof %zu",
              sRoots[i].plan->name, sRoots[i].plan->nativeSize, sRoots[i].nativeSize);
}

/* GBA bytes -> native -> GBA, into a buffer that still holds the first GBA
 * bytes, as save.c's shadow buffer would. Everything comes back except the
 * script pointers, which come back as 0. */
static void TestRoundTripKeepsEverythingButScriptPointers(void)
{
    for (size_t r = 0; r < ARRAY_COUNT(sRoots); r++)
    {
        const struct Root *root = &sRoots[r];
        uint32_t gbaSize = root->plan->gbaSize;
        uint8_t *gba = malloc(gbaSize), *back = malloc(gbaSize), *native = malloc(root->nativeSize);

        for (int seed = 0; seed < 8; seed++)
        {
            uint32_t changed = 0, changedToZero = 0;

            FillRandom(gba, gbaSize);
            FillRandom(native, root->nativeSize);
            root->fromGba(gba, native);
            memcpy(back, gba, gbaSize);
            root->toGba(native, back);
            for (uint32_t i = 0; i < gbaSize; i++)
            {
                if (back[i] != gba[i])
                {
                    changed++;
                    changedToZero += back[i] == 0;
                }
            }
            /* A random byte is 0 one time in 256, so allow a few unchanged pointer bytes. */
            CHECK(changed == changedToZero && changed <= root->zeroedPointerBytes
                      && changed + root->zeroedPointerBytes / 64 + 2 >= root->zeroedPointerBytes,
                  "%s seed %d: %u bytes changed (%u to zero), expected about %u zeroed pointer bytes",
                  root->plan->name, seed, changed, changedToZero, root->zeroedPointerBytes);
        }
        free(gba);
        free(back);
        free(native);
    }
}

/* Every GBA byte that is not padding is written by ToGba: start from the
 * complement of the expected bytes and count what stays. */
static void TestToGbaWritesEveryField(void)
{
    for (size_t r = 0; r < ARRAY_COUNT(sRoots); r++)
    {
        const struct Root *root = &sRoots[r];
        uint32_t gbaSize = root->plan->gbaSize, untouched = 0, padding = 0;
        uint8_t *gba = malloc(gbaSize), *back = malloc(gbaSize), *native = malloc(root->nativeSize);

        FillRandom(gba, gbaSize);
        for (uint32_t i = 0; i < gbaSize; i++)
            gba[i] &= 0x7F; /* so ~gba is never 0, which a zeroed pointer byte would match */
        root->fromGba(gba, native);
        for (uint32_t i = 0; i < gbaSize; i++)
            back[i] = ~gba[i];
        root->toGba(native, back);
        for (uint32_t i = 0; i < gbaSize; i++)
            untouched += back[i] == (uint8_t)~gba[i];
        for (uint32_t s = 0; s < root->plan->stepCount; s++)
            if (root->plan->steps[s].op == SAVE_LAYOUT_GBA_PAD)
                padding += root->plan->steps[s].len;
        CHECK(untouched == padding, "%s: %u GBA bytes not written, %u are padding", root->plan->name, untouched,
              padding);
        /* GBA-only padding is the space apcs-gnu adds; it is a small part of the struct. */
        CHECK(padding * 20 < gbaSize, "%s: %u of %u GBA bytes are padding", root->plan->name, padding, gbaSize);
        free(gba);
        free(back);
        free(native);
    }
}

static uint32_t ReadU32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t ReadU16(const uint8_t *p)
{
    return p[0] | p[1] << 8;
}

/* Native fields set through C land where pret's offset comments (written for
 * the retail ROM) put them. Picked from both sides of every layout shift. */
static void TestNativeFieldsLandAtRetailOffsets(void)
{
    static struct SaveBlock2 sb2;
    static struct SaveBlock1 sb1;
    static uint8_t g2[SAVE_LAYOUT_GBA_SIZE_SaveBlock2], g1[SAVE_LAYOUT_GBA_SIZE_SaveBlock1];

    memset(&sb2, 0, sizeof(sb2));
    memcpy(sb2.playerName, "\xBB\xBC\xBD\xBE\xBF\xC0\xC1\xFF", 8);
    sb2.playerTrainerId[0] = 0x12;
    sb2.playTimeHours = 0x0123;
    sb2.optionsTextSpeed = 2;
    sb2.optionsWindowFrameType = 17;
    sb2.encryptionKey = 0xCAFEF00D;
    sb2.lastBerryTreeUpdate.days = 0x4321;
    sb2.gcnLinkFlags = 0xA5A5A5A5;
    SaveLayout_SaveBlock2_ToGba(&sb2, g2);
    CHECK(memcmp(g2, "\xBB\xBC\xBD\xBE\xBF\xC0\xC1\xFF", 8) == 0, "SaveBlock2.playerName at 0x00");
    CHECK(g2[0x0A] == 0x12, "SaveBlock2.playerTrainerId at 0x0A");
    CHECK(ReadU16(g2 + 0x0E) == 0x0123, "SaveBlock2.playTimeHours at 0x0E");
    CHECK(ReadU16(g2 + 0x14) == (2 | 17 << 3), "SaveBlock2 options bit fields at 0x14: %04x", ReadU16(g2 + 0x14));
    CHECK(ReadU16(g2 + 0xA0) == 0x4321, "SaveBlock2.lastBerryTreeUpdate at 0xA0");
    CHECK(ReadU32(g2 + 0xA8) == 0xA5A5A5A5, "SaveBlock2.gcnLinkFlags at 0xA8");
    CHECK(ReadU32(g2 + 0xAC) == 0xCAFEF00D, "SaveBlock2.encryptionKey at 0xAC");

    memset(&sb1, 0, sizeof(sb1));
    sb1.playerPartyCount = 3;
    sb1.money = 0x00098765;
    sb1.coins = 0x1234;
    sb1.pcItems[0].itemId = 0x0D;
    sb1.bagPocket_Berries[45].quantity = 0x77;
    sb1.pokeblocks[39].feel = 0x5A;
    sb1.seen1[0] = 0x81;
    sb1.objectEventTemplates[0].localId = 0x11;
    sb1.objectEventTemplates[63].flagId = 0x0456;
    sb1.objectEventTemplates[63].script = (const u8 *)&sb1;
    sb1.flags[0] = 0x80;
    sb1.vars[0] = 0x4455;
    sb1.gameStats[0] = 0x01020304;
    sb1.berryTrees[127].berry = 0x2B;
    sb1.mail[MAIL_COUNT - 1].itemId = 0x0079;
    sb1.contestWinners[0].personality = 0xDEADBEEF;
    sb1.enigmaBerry.checksum = 0x13572468;
    sb1.trainerHill.timer = 0x3141;
    sb1.waldaPhrase.patternUnlocked = 1;
    SaveLayout_SaveBlock1_ToGba(&sb1, g1);
    CHECK(g1[0x234] == 3, "SaveBlock1.playerPartyCount at 0x234");
    CHECK(ReadU32(g1 + 0x490) == 0x00098765, "SaveBlock1.money at 0x490");
    CHECK(ReadU16(g1 + 0x494) == 0x1234, "SaveBlock1.coins at 0x494");
    CHECK(ReadU16(g1 + 0x498) == 0x0D, "SaveBlock1.pcItems at 0x498");
    CHECK(ReadU16(g1 + 0x790 + 45 * 4 + 2) == 0x77, "SaveBlock1.bagPocket_Berries[45] at 0x790");
    CHECK(g1[0x848 + 39 * 8 + 6] == 0x5A, "SaveBlock1.pokeblocks[39].feel at 0x848 + 39 * 8 + 6");
    CHECK(g1[0x988] == 0x81, "SaveBlock1.seen1 at 0x988");
    CHECK(g1[0xC70] == 0x11, "SaveBlock1.objectEventTemplates[0].localId at 0xC70");
    CHECK(ReadU16(g1 + 0xC70 + 63 * 24 + 20) == 0x0456, "objectEventTemplates[63].flagId");
    CHECK(ReadU32(g1 + 0xC70 + 63 * 24 + 16) == 0, "objectEventTemplates[63].script written as 0");
    CHECK(g1[0x1270] == 0x80, "SaveBlock1.flags at 0x1270");
    CHECK(ReadU16(g1 + 0x139C) == 0x4455, "SaveBlock1.vars at 0x139C");
    CHECK(ReadU32(g1 + 0x159C) == 0x01020304, "SaveBlock1.gameStats at 0x159C");
    CHECK(g1[0x169C + 127 * 8] == 0x2B, "SaveBlock1.berryTrees[127] at 0x169C + 127 * 8");
    CHECK(ReadU16(g1 + 0x2BE0 + (MAIL_COUNT - 1) * 36 + 0x20) == 0x0079, "SaveBlock1.mail[last].itemId");
    CHECK(ReadU32(g1 + 0x2E90) == 0xDEADBEEF, "SaveBlock1.contestWinners at 0x2E90");
    CHECK(ReadU32(g1 + 0x31F8 + 0x34 - 4) == 0x13572468, "SaveBlock1.enigmaBerry.checksum at 0x31F8 + 0x30");
    CHECK(ReadU32(g1 + 0x3D64) == 0x3141, "SaveBlock1.trainerHill.timer at 0x3D64");
    CHECK(g1[0x3D70 + 0x16] & 1, "SaveBlock1.waldaPhrase.patternUnlocked near 0x3D86");
}

static uint32_t CountSetBits(const void *p, size_t n)
{
    uint32_t count = 0;
    for (size_t i = 0; i < n; i++)
        count += __builtin_popcount(((const uint8_t *)p)[i]);
    return count;
}

struct LeafBytes {
    uint32_t nativeOffset, size, gbaOffset;
    const char *path;
};

struct LeafBits {
    uint32_t containerOffset, gbaBit, bits;
    void (*set)(void *container, uint32_t value);
    uint32_t (*get)(const void *container);
    const char *path;
};

struct LeafTable {
    const struct SaveLayoutPlan *plan;
    size_t nativeSize;
    void (*toGba)(const void *, uint8_t *);
    void (*fromGba)(const uint8_t *, void *);
    const struct LeafBytes *bytes;
    uint32_t byteCount;
    const struct LeafBits *bitFields;
    uint32_t bitFieldCount;
};

static uint32_t GetBits(const uint8_t *p, uint32_t bit, uint32_t bits)
{
    uint32_t v = 0;
    for (uint32_t i = 0; i < bits; i++)
        v |= (uint32_t)((p[(bit + i) / 8] >> ((bit + i) % 8)) & 1) << i;
    return v;
}

static void SetBits(uint8_t *p, uint32_t bit, uint32_t bits)
{
    for (uint32_t i = 0; i < bits; i++)
        p[(bit + i) / 8] |= 1 << ((bit + i) % 8);
}

#include "leaf_checks.inc"

/* One leaf at a time: set every bit of a native member (placed by the
 * compiler: offsetof, sizeof, bit-field assignment), export, and exactly
 * those bits must appear at the leaf's GBA position (GBA DWARF, checked
 * against the GBA compiler's offsetof by asserts.c); then the other way
 * round. Bit counts catch bytes written anywhere else. Pointers are tested
 * by their own policies above. */
static void TestEveryLeafLandsInPlace(void)
{
    uint32_t checked = 0;

    for (size_t t = 0; t < ARRAY_COUNT(sLeafTables); t++)
    {
        const struct LeafTable *lt = &sLeafTables[t];
        uint32_t gbaSize = lt->plan->gbaSize;
        uint8_t *n = calloc(1, lt->nativeSize), *g = calloc(1, gbaSize);

        for (uint32_t i = 0; i < lt->byteCount; i++)
        {
            const struct LeafBytes *l = &lt->bytes[i];
            memset(n, 0, lt->nativeSize);
            memset(n + l->nativeOffset, 0xFF, l->size);
            memset(g, 0, gbaSize);
            lt->toGba(n, g);
            CHECK(CountSetBits(g + l->gbaOffset, l->size) == 8 * l->size && CountSetBits(g, gbaSize) == 8 * l->size,
                  "%s.%s: ToGba should land at GBA +%u", lt->plan->name, l->path, l->gbaOffset);
            memset(g, 0, gbaSize);
            memset(g + l->gbaOffset, 0xFF, l->size);
            memset(n, 0, lt->nativeSize);
            lt->fromGba(g, n);
            CHECK(CountSetBits(n + l->nativeOffset, l->size) == 8 * l->size
                      && CountSetBits(n, lt->nativeSize) == 8 * l->size,
                  "%s.%s: FromGba of GBA +%u should land in it", lt->plan->name, l->path, l->gbaOffset);
            checked++;
        }
        for (uint32_t i = 0; i < lt->bitFieldCount; i++)
        {
            const struct LeafBits *l = &lt->bitFields[i];
            uint32_t mask = (uint32_t)((1ull << l->bits) - 1);
            memset(n, 0, lt->nativeSize);
            l->set(n + l->containerOffset, mask);
            memset(g, 0, gbaSize);
            lt->toGba(n, g);
            CHECK(GetBits(g, l->gbaBit, l->bits) == mask && CountSetBits(g, gbaSize) == l->bits,
                  "%s.%s: ToGba should land at GBA bit %u", lt->plan->name, l->path, l->gbaBit);
            memset(g, 0, gbaSize);
            SetBits(g, l->gbaBit, l->bits);
            memset(n, 0, lt->nativeSize);
            lt->fromGba(g, n);
            CHECK((l->get(n + l->containerOffset) & mask) == mask && CountSetBits(n, lt->nativeSize) == l->bits,
                  "%s.%s: FromGba of GBA bit %u should land in it", lt->plan->name, l->path, l->gbaBit);
            checked++;
        }
        free(n);
        free(g);
    }
    printf("  %u leaves set through C member access landed in place, both directions\n", checked);
}


/* src/berry.c GetEnigmaBerryChecksum: the byte sum of the struct up to the
 * checksum, in whatever layout the running build has. */
static uint32_t ByteSum(const void *p, size_t n)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < n; i++)
        sum += ((const uint8_t *)p)[i];
    return sum;
}

/* An e-Reader Enigma Berry from mGBA is still valid natively, and still valid
 * for mGBA after the native build saves it again. */
static void TestEnigmaBerryChecksumHoldsBothWays(void)
{
    static uint8_t gba[SAVE_LAYOUT_GBA_SIZE_SaveBlock1], back[SAVE_LAYOUT_GBA_SIZE_SaveBlock1];
    static struct SaveBlock1 sb1;
    uint8_t *berry = gba + 0x31F8;
    uint32_t sum;

    FillRandom(gba, sizeof(gba));
    FillRandom(&sb1, sizeof(sb1));
    sum = ByteSum(berry, 0x30);
    memcpy(berry + 0x30, &sum, 4);
    SaveLayout_SaveBlock1_FromGba(gba, &sb1);
    CHECK(ByteSum(&sb1.enigmaBerry, sizeof(sb1.enigmaBerry) - sizeof(sb1.enigmaBerry.checksum))
              == sb1.enigmaBerry.checksum,
          "imported Enigma Berry fails the native checksum");
    CHECK((uintptr_t)sb1.enigmaBerry.berry.description1 == ReadU32(berry + 12), "description1 carried as raw32");

    memcpy(back, gba, sizeof(back));
    SaveLayout_SaveBlock1_ToGba(&sb1, back);
    CHECK(ByteSum(back + 0x31F8, 0x30) == ReadU32(back + 0x31F8 + 0x30), "exported Enigma Berry fails the GBA checksum");
}

/* src/save.c CalculateChecksum. */
static uint16_t SectorChecksum(const uint8_t *data, uint32_t size)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < size / 4; i++)
        sum += ReadU32(data + i * 4);
    return (uint16_t)((sum >> 16) + sum);
}

/* A retail save, as mGBA writes it: every valid sector's checksum holds over
 * the GBA chunk sizes, and the newest slot round-trips. */
static void TestRetailSave(const char *path)
{
    static uint8_t flash[SECTOR_SIZE * SECTORS_COUNT];
    static uint8_t blocks[3][SECTOR_DATA_SIZE * 9], back[SECTOR_DATA_SIZE * 9];
    static uint8_t native[sizeof(struct PokemonStorage) + sizeof(struct SaveBlock1)];
    const struct Root *roots[3] = {&sRoots[0], &sRoots[1], &sRoots[2]};
    const uint32_t firstId[3] = {0, 1, 5};
    uint32_t best = 0, bestSlot = 0, ok = 0;
    FILE *f = fopen(path, "rb");

    CHECK(f && fread(flash, 1, sizeof(flash), f) == sizeof(flash), "%s: cannot read 128 KiB", path);
    if (f)
        fclose(f);
    for (uint32_t slot = 0; slot < NUM_SAVE_SLOTS; slot++)
    {
        const uint8_t *s = flash + slot * NUM_SECTORS_PER_SLOT * SECTOR_SIZE;
        if (ReadU32(s + SECTOR_SIGNATURE_OFFSET) == SECTOR_SIGNATURE && ReadU32(s + SECTOR_COUNTER_OFFSET) >= best)
        {
            best = ReadU32(s + SECTOR_COUNTER_OFFSET);
            bestSlot = slot;
        }
    }
    for (uint32_t i = 0; i < NUM_SECTORS_PER_SLOT; i++)
    {
        const uint8_t *s = flash + (bestSlot * NUM_SECTORS_PER_SLOT + i) * SECTOR_SIZE;
        uint16_t id = ReadU16(s + offsetof(struct SaveSector, id));
        int b = id == 0 ? 0 : id <= 4 ? 1 : 2;
        uint32_t chunk = id - firstId[b];
        uint32_t size = roots[b]->plan->gbaSize - chunk * SECTOR_DATA_SIZE;

        if (size > SECTOR_DATA_SIZE)
            size = SECTOR_DATA_SIZE;
        CHECK(ReadU32(s + SECTOR_SIGNATURE_OFFSET) == SECTOR_SIGNATURE, "%s: sector %u signature", path, i);
        CHECK(SectorChecksum(s, size) == ReadU16(s + offsetof(struct SaveSector, checksum)),
              "%s: sector id %u checksum over %u bytes", path, id, size);
        ok += SectorChecksum(s, size) == ReadU16(s + offsetof(struct SaveSector, checksum));
        memcpy(blocks[b] + chunk * SECTOR_DATA_SIZE, s, size);
    }
    for (int b = 0; b < 3; b++)
    {
        const struct Root *root = roots[b];
        uint32_t diff = 0;

        root->fromGba(blocks[b], native);
        memcpy(back, blocks[b], root->plan->gbaSize);
        root->toGba(native, back);
        for (uint32_t i = 0; i < root->plan->gbaSize; i++)
            diff += back[i] != blocks[b][i];
        CHECK(diff <= root->zeroedPointerBytes, "%s: %s changed %u bytes on a round trip", path, root->plan->name,
              diff);
        if (b == 1)
            printf("  %s: slot %u counter %u, %u/14 sector checksums hold at GBA sizes, SaveBlock1 round trip "
                   "zeroed %u script pointer bytes\n",
                   path, bestSlot, best, ok, diff);
    }
}

int main(int argc, char **argv)
{
    TestGbaSizesAreRetail();
    TestNativeSizesAreTheCompilers();
    TestRoundTripKeepsEverythingButScriptPointers();
    TestToGbaWritesEveryField();
    TestNativeFieldsLandAtRetailOffsets();
    TestEnigmaBerryChecksumHoldsBothWays();
    TestEveryLeafLandsInPlace();
    for (int i = 1; i < argc; i++)
        TestRetailSave(argv[i]);
    printf("save_layout_test: %s (%d failures)\n", sFailures ? "FAIL" : "ok", sFailures);
    return sFailures != 0;
}
