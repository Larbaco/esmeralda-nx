# Builds every generated file pret's C and data sources pull in (graphics,
# map data, songs, sound samples, generated headers), using pret's own rules.
#
# Run from the root of a patched pret build copy:
#   make -f <this file> -j$(nproc) native-assets
#
# pret's Makefile turns each object's scaninc dependencies into rules for the
# assets it includes. We want those assets but not the ARM objects, so the
# object recipes are replaced by a stamp: the assets are built as the
# stamps' prerequisites and nothing is compiled.
include Makefile

STAMP = @mkdir -p $(@D) && touch $@

$(C_BUILDDIR)/%.o: $(C_SUBDIR)/%.c
	$(STAMP)
$(DATA_ASM_BUILDDIR)/%.o: $(DATA_ASM_SUBDIR)/%.s
	$(STAMP)
$(MID_BUILDDIR)/%.o: $(MID_ASM_DIR)/%.s
	$(STAMP)
$(DATA_ASM_BUILDDIR)/maps.o:
	$(STAMP)
$(DATA_ASM_BUILDDIR)/map_events.o:
	$(STAMP)

native-assets: $(C_OBJS) $(DATA_ASM_OBJS) $(MID_OBJS)
	@echo "pret assets: up to date"
.PHONY: native-assets
