# Compila el .dol de Wii con devkitPPC:   make -C platform/wii
ifeq ($(strip $(DEVKITPPC)),)
$(error Falta DEVKITPPC (usa la imagen devkitpro/devkitppc))
endif

include $(DEVKITPPC)/wii_rules

ROOT  := ../..
BUILD := $(ROOT)/build/wii
NAME  := asciiengine

SOURCES := $(wildcard $(ROOT)/engine/assets/*.cpp) \
           $(wildcard $(ROOT)/engine/audio/*.cpp) \
           $(wildcard $(ROOT)/engine/core/*.cpp) \
           $(wildcard $(ROOT)/engine/renderer/*.cpp) \
           $(wildcard $(ROOT)/game/*.cpp) \
           main.cpp

OBJECTS := $(addprefix $(BUILD)/,$(notdir $(SOURCES:.cpp=.wii.o))) \
           $(BUILD)/embedded.wii.o
ASSETS  := $(shell find $(ROOT)/assets -type f)

VPATH := $(sort $(dir $(SOURCES)))

INCLUDES := -I$(ROOT)/engine -I$(ROOT)/game -I$(LIBOGC_INC)
FLAGS    := -O3 -Wall -std=gnu++17 -fno-exceptions -fno-rtti $(MACHDEP) $(INCLUDES)
LIBS     := -lfat -lwiiuse -lbte -lasnd -logc -lm

.PHONY: all clean

all: $(BUILD)/$(NAME).dol

$(BUILD):
	mkdir -p $@

$(BUILD)/embedded.cpp: $(ASSETS) $(ROOT)/tools/embed.sh | $(BUILD)
	sh $(ROOT)/tools/embed.sh $(ROOT)/assets $@

$(BUILD)/embedded.wii.o: $(BUILD)/embedded.cpp
	$(CXX) $(FLAGS) -c $< -o $@

$(BUILD)/%.wii.o: %.cpp | $(BUILD)
	$(CXX) $(FLAGS) -MMD -MP -c $< -o $@

$(BUILD)/$(NAME).elf: $(OBJECTS)
	$(CXX) $(MACHDEP) $^ -L$(LIBOGC_LIB) $(LIBS) -o $@

$(BUILD)/$(NAME).dol: $(BUILD)/$(NAME).elf
	$(DEVKITPRO)/tools/bin/elf2dol $< $@

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
