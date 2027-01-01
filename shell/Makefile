# Console build of the shell. Run through tools/build_all.sh, which prepares
# third_party/ulaunch first (uCommon and its headers are linked).
include $(DEVKITPRO)/libnx/switch_rules

ROOT   := $(abspath ..)
UL     := $(ROOT)/third_party/ulaunch
OUT    := $(ROOT)/out/shell
VERSION ?= 0.1.0-dev
UL_DEFS := -DUL_MAJOR=1 -DUL_MINOR=2 -DUL_MICRO=6 -DUL_VERSION=\"1.2.6\"

ARCH   := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
INC    := $(ROOT)/core/include $(ROOT)/boot/src $(ROOT)/shell/src $(ROOT)/third_party/json $(ROOT)/third_party/stb $(ROOT)/third_party/qrcodegen \
          $(UL)/projects/uMenu/include $(UL)/libs/uCommon/include $(UL)/libs/json/single_include/nlohmann $(UL)/libs/zip/src \
          $(UL)/libs/libnx-ext/libnx-ext/include $(UL)/libs/libnx-ext/libnx-ipcext/include $(LIBNX)/include $(PORTLIBS)/include
FLAGS  := -g -O2 -ffunction-sections -fdata-sections -Wall $(ARCH) -D__SWITCH__ $(UL_DEFS) -DVERTEX_VERSION=\"$(VERSION)\" $(addprefix -I,$(INC)) -MMD -MP
CXXF   := $(FLAGS) -std=gnu++23

SRC    := $(wildcard $(ROOT)/core/src/*.cpp src/*.cpp platform/switch/*.cpp) $(ROOT)/boot/src/boot_animation.cpp \
          $(addprefix $(UL)/projects/uMenu/source/ul/menu/,smi/smi_MenuProtocol.cpp smi/sf/sf_PrivateService.cpp am/am_LibraryAppletUtils.cpp am/am_LibnxLibappletWrap.cpp)
OBJ    := $(patsubst %.cpp,$(OUT)/obj/%.o,$(notdir $(SRC))) $(OUT)/obj/qrcodegen.o $(patsubst %.c,$(OUT)/obj/%.o,$(notdir $(wildcard $(ROOT)/third_party/lzma/*.c)))
VPATH  := $(sort $(dir $(SRC))) $(ROOT)/third_party/qrcodegen $(ROOT)/third_party/lzma

LIBS   := -L$(UL)/libs/uCommon/lib -L$(UL)/libs/libnx-ext/libnx-ext/lib -L$(UL)/libs/libnx-ext/libnx-ipcext/lib -L$(PORTLIBS)/lib -L$(LIBNX)/lib \
          -luCommon -lnx-ipcext -lnx-ext -lcurl -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lz -lnx
LDF    := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--gc-sections -Wl,-wrap,libappletLaunch -Wl,-wrap,libappletStart -Wl,-wrap,__syscall_thread_create -Wl,-wrap,abort -Wl,-Map,$(OUT)/shell.map

all: $(OUT)/shell.nso $(OUT)/shell.npdm
$(OUT)/shell.nso: $(OUT)/shell.elf
$(OUT)/shell.npdm: shell.json
	@mkdir -p $(OUT)
	npdmtool $< $@
$(OUT)/shell.elf: $(OBJ)
	$(CXX) $(LDF) $^ $(LIBS) -o $@
$(OUT)/obj/%.o: %.cpp | $(OUT)/obj
	$(CXX) $(CXXF) -c $< -o $@
$(OUT)/obj/%.o: %.c | $(OUT)/obj
	$(CC) $(FLAGS) -c $< -o $@
$(OUT)/obj:
	@mkdir -p $@
clean:
	rm -rf $(OUT)
-include $(OBJ:.o=.d)
.PHONY: all clean
