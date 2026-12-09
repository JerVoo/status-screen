# Host simulator of the board UI. Needs a firmware build first (for managed_components) and ESP-IDF (cJSON).
ROOT := $(abspath ../..)
IDF_PATH ?= $(HOME)/esp/esp-idf-v5.5
L := $(ROOT)/firmware/managed_components/lvgl__lvgl
M := $(ROOT)/firmware/main
J := $(IDF_PATH)/components/json/cJSON
BUILD := build
CFLAGS := -O1 -w -DLV_CONF_INCLUDE_SIMPLE -I. -I$(L) -I$(M) -I$(M)/assets -I$(ROOT)/firmware/components/board -I$(J)
LVSRC := $(shell find $(L)/src -name '*.c')
LVOBJ := $(patsubst $(L)/%.c,$(BUILD)/lvgl/%.o,$(LVSRC))
APP := $(M)/ui.c $(M)/frame.c $(M)/face.c $(wildcard $(M)/assets/*.c) sim.c board_stub.c $(J)/cJSON.c

$(BUILD)/sim: $(LVOBJ) $(APP)
	gcc $(CFLAGS) -o $@ $(APP) $(LVOBJ) -lm

$(BUILD)/lvgl/%.o: $(L)/%.c
	@mkdir -p $(dir $@)
	@gcc $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD)
