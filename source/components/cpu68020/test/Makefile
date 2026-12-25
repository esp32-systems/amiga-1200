# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   The 68020 tested against Musashi, which is downloaded and only used here.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       make test           Eight at once, each with its own seed
#       make one SEED=3 RUNS=1000 [TRACE=<run>]
#
MUSASHI_VERSION = 313ebf1bd9f4d0d93341eb5ce21fd8a119e9dbdd
BUILD = build
PYTHON = python3
MUSASHI = $(BUILD)/musashi-$(MUSASHI_VERSION)
RUNS = 20000
SEED = 1
TRACE = -1
JOBS = 1 2 3 4 5 6 7 8

CFLAGS = -O2 -Wall -Wno-unused-variable -Wno-unused-function -DRUNTIME -DDEBUG -I../include -I../../common/include
CORE = $(BUILD)/cpu_core.o $(BUILD)/cpu_decode.o $(BUILD)/cpu_patterns.o $(BUILD)/cpu_disassemble.o
MUS = $(BUILD)/m68kcpu.o $(BUILD)/m68kops.o $(BUILD)/musashi.o $(BUILD)/softfloat.o

test: $(BUILD)/random
	@for s in $(JOBS); do $(BUILD)/random $(RUNS) $$s >$(BUILD)/random.$$s.txt 2>&1 & done ; wait ; \
	 for s in $(JOBS); do tail -1 $(BUILD)/random.$$s.txt ; done ; ! grep -L " 0 failures" $(BUILD)/random.[0-9].txt | grep .

one: $(BUILD)/random
	$(BUILD)/random $(RUNS) $(SEED) $(TRACE)

$(MUSASHI)/m68kops.c:
	mkdir -p $(BUILD)
	rm -rf $(MUSASHI).download
	git init -q $(MUSASHI).download
	git -C $(MUSASHI).download remote add origin https://github.com/kstenerud/Musashi.git
	git -C $(MUSASHI).download fetch -q --depth 1 origin $(MUSASHI_VERSION)
	git -C $(MUSASHI).download -c advice.detachedHead=false checkout -q FETCH_HEAD
	sed -i 's/^#define M68K_EMULATE_TRACE .*/#define M68K_EMULATE_TRACE M68K_OPT_ON/' $(MUSASHI).download/m68kconf.h
	sed -i 's/^#define M68K_EMULATE_INT_ACK .*/#define M68K_EMULATE_INT_ACK M68K_OPT_ON/' $(MUSASHI).download/m68kconf.h
	$(PYTHON) patch.py $(MUSASHI).download
	$(CC) -o $(MUSASHI).download/m68kmake $(MUSASHI).download/m68kmake.c
	cd $(MUSASHI).download && ./m68kmake
	rm -rf $(MUSASHI)
	mv $(MUSASHI).download $(MUSASHI)

$(BUILD)/m68kcpu.o $(BUILD)/m68kops.o : $(BUILD)/%.o : $(MUSASHI)/m68kops.c
	$(CC) -w -O2 -I$(MUSASHI) -c $(MUSASHI)/$*.c -o $@
$(BUILD)/softfloat.o : $(MUSASHI)/m68kops.c
	$(CC) -w -O2 -I$(MUSASHI) -c $(MUSASHI)/softfloat/softfloat.c -o $@
$(BUILD)/musashi.o : musashi.c musashi.h $(MUSASHI)/m68kops.c
	$(CC) -w -O2 -I$(MUSASHI) -c musashi.c -o $@
$(BUILD)/%.o : ../src/%.c $(wildcard ../include/*.h)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/random : random.c musashi.h $(CORE) $(MUS)
	$(CC) $(CFLAGS) -o $@ random.c $(CORE) $(MUS) -lm

clean:
	rm -f $(BUILD)/*.o $(BUILD)/random $(BUILD)/random.*.txt

.PHONY: test one clean
