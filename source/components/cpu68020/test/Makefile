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
$(shell mkdir -p $(BUILD))
PYTHON = python3
MUSASHI = $(BUILD)/musashi-$(MUSASHI_VERSION)
RUNS = 20000
SEED = 1
TRACE = -1
JOBS = 1 2 3 4 5 6 7 8

CFLAGS = -O2 -Wall -Wno-unused-variable -Wno-unused-function -DRUNTIME -DDEBUG -I../include -I../../../shared/systems/common/include
CORE = $(BUILD)/cpu_core.o $(BUILD)/cpu_68000.o $(BUILD)/cpu_decode.o $(BUILD)/cpu_patterns.o $(BUILD)/cpu_disassemble.o
MUS = $(BUILD)/m68kcpu.o $(BUILD)/m68kops.o $(BUILD)/musashi.o $(BUILD)/softfloat.o

test: $(BUILD)/random $(BUILD)/exceptions $(BUILD)/disassembly
	$(BUILD)/exceptions
	$(BUILD)/disassembly
	@for s in $(JOBS); do $(BUILD)/random $(RUNS) $$s >$(BUILD)/random.$$s.txt 2>&1 & done ; wait ; \
	 for s in $(JOBS); do $(BUILD)/random $(RUNS) $$s -1 68000 >$(BUILD)/random.1$$s.txt 2>&1 & done ; wait ; \
	 for s in $(JOBS); do tail -1 $(BUILD)/random.$$s.txt ; tail -1 $(BUILD)/random.1$$s.txt ; done ; ! grep -L " 0 failures" $(BUILD)/random.[0-9].txt $(BUILD)/random.1[0-9].txt | grep .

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

$(BUILD)/m68kcpu.o $(BUILD)/m68kops.o $(BUILD)/m68kdasm.o : $(BUILD)/%.o : $(MUSASHI)/m68kops.c
	$(CC) -w -O2 -I$(MUSASHI) -c $(MUSASHI)/$*.c -o $@
$(BUILD)/softfloat.o : $(MUSASHI)/m68kops.c
	$(CC) -w -O2 -I$(MUSASHI) -c $(MUSASHI)/softfloat/softfloat.c -o $@
$(BUILD)/musashi.o : musashi.c musashi.h $(MUSASHI)/m68kops.c
	$(CC) -w -O2 -I$(MUSASHI) -c musashi.c -o $@
$(BUILD)/%.o : ../src/%.c $(wildcard ../include/*.h)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/disassembly : disassembly.c $(CORE) $(MUS) $(BUILD)/m68kdasm.o
	$(CC) $(CFLAGS) -o $@ disassembly.c $(CORE) $(MUS) $(BUILD)/m68kdasm.o -lm
$(BUILD)/exceptions : exceptions.c $(CORE)
	$(CC) $(CFLAGS) -o $@ exceptions.c $(CORE)
$(BUILD)/single : single.c $(CORE)
	$(CC) $(CFLAGS) -o $@ single.c $(CORE)
#
#       SingleStepTests' 68000 tests (from an emulator, Clock Signal) : 200MB, downloaded once, and made into 520MB of text.
#
SINGLE_VERSION = e0d5ece9670205cc84a0101081837deb446f86a3
DOWNLOAD = $(BUILD)/680x0-$(SINGLE_VERSION)
SINGLE = $(BUILD)/tests

$(DOWNLOAD):
	mkdir -p $(BUILD)
	rm -rf $@.download
	git init -q $@.download
	git -C $@.download remote add origin https://github.com/SingleStepTests/680x0.git
	git -C $@.download fetch -q --depth 1 origin $(SINGLE_VERSION)
	git -C $@.download -c advice.detachedHead=false checkout -q FETCH_HEAD
	mv $@.download $@

$(SINGLE)/map.txt: | $(DOWNLOAD)
	$(PYTHON) convert.py $(DOWNLOAD)/68000/v1 $(DOWNLOAD)/map/68000.official.json $(SINGLE)

single: $(BUILD)/single $(SINGLE)/map.txt
	ls $(SINGLE)/*.txt | grep -v map.txt | xargs -P 8 -n 4 $(BUILD)/single >$(BUILD)/single.txt ; true
	ls $(SINGLE)/*.txt | grep -v map.txt | xargs -P 8 -n 4 $(BUILD)/single 68000 >>$(BUILD)/single.txt ; true
	@awk '/tests/ { t += $$2;f += $$4;e += $$6;k += $$8 } /tests/ && $$4 > 0 { print } END { print t,"tests,",f,"failures,",e,"exceptions,",k,"skipped";exit f != 0 }' $(BUILD)/single.txt

$(BUILD)/random : random.c musashi.h $(CORE) $(MUS)
	$(CC) $(CFLAGS) -o $@ random.c $(CORE) $(MUS) -lm

clean:
	rm -f $(BUILD)/*.o $(BUILD)/random $(BUILD)/exceptions $(BUILD)/disassembly $(BUILD)/random.*.txt

.PHONY: test one single clean
