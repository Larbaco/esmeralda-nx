/*
 * easychat.c: boot.log lines for the Easy Chat picker's alphabetical lists
 * (src/easy_chat.c, patch 0262). With ESMERALDA_EASYCHAT_DUMP set (host
 * runs only) the IDs of each letter's words are written too, so a test can
 * compare the order the game built with the one tools/translation/
 * easychat_order.py computes from the catalog.
 */
#include <stdio.h>
#include <stdlib.h>

#include "frame.h"
#ifdef __SWITCH__
#include "switch/nx_host.h"
#endif

int PlatformEasyChatDumping(void)
{
#ifndef __SWITCH__
    static int dump = -1;

    if (dump < 0)
        dump = getenv("ESMERALDA_EASYCHAT_DUMP") != NULL;
    return dump;
#else
    return 0;
#endif
}

void PlatformEasyChatList(char kind, int index, const unsigned short *words, int count)
{
#ifndef __SWITCH__
    if (!PlatformEasyChatDumping())
        return;
    fprintf(stderr, "easychat: %s %d:", kind == 'l' ? "letter" : "group", index);
    for (int i = 0; i < count; i++)
        fprintf(stderr, " %04x", (unsigned)words[i]);
    fputc('\n', stderr);
#else
    (void)kind;
    (void)index;
    (void)words;
    (void)count;
#endif
}

void PlatformEasyChatOrder(int ptbr, int total)
{
#ifdef __SWITCH__
    nx_host_log("easychat: alphabet by the %s text, %d words at frame %u", ptbr ? "pt-BR" : "English", total,
                (unsigned)frame_count());
#else
    fprintf(stderr, "easychat: alphabet by the %s text, %d words at frame %u\n", ptbr ? "pt-BR" : "English", total,
            (unsigned)frame_count());
#endif
}
