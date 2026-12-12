ROOT_DIR := $(realpath ../../..)
include $(ROOT_DIR)/config.mk

CONFIGS := $(if $(findstring -DVX_CFG_NUM_CORES,$(CONFIGS)),$(CONFIGS),$(CONFIGS) -DVX_CFG_NUM_CORES=2)
CONFIGS := $(if $(findstring -DVX_CFG_TWO_WORLD_ENABLE,$(CONFIGS)),$(CONFIGS),$(CONFIGS) -DVX_CFG_TWO_WORLD_ENABLE)
CONFIGS := $(if $(findstring -DVX_CFG_SECURE_CORE_MASK,$(CONFIGS)),$(CONFIGS),$(CONFIGS) -DVX_CFG_SECURE_CORE_MASK=2)
CONFIGS := $(if $(findstring -DVX_CFG_L2_ENABLE,$(CONFIGS)),$(CONFIGS),$(CONFIGS) -DVX_CFG_L2_ENABLE)
CONFIGS := $(if $(findstring -DVX_CFG_L2_NUM_BANKS,$(CONFIGS)),$(CONFIGS),$(CONFIGS) -DVX_CFG_L2_NUM_BANKS=1)
CONFIGS := $(if $(findstring -DVX_CFG_L2_MSHR_SIZE,$(CONFIGS)),$(CONFIGS),$(CONFIGS) -DVX_CFG_L2_MSHR_SIZE=2)
CONFIGS := $(if $(findstring -DVX_CFG_PLATFORM_MEMORY_LATENCY,$(CONFIGS)),$(CONFIGS),$(CONFIGS) -DVX_CFG_PLATFORM_MEMORY_LATENCY=64)

PROJECT := mshr_contention
SRC_DIR := $(VORTEX_HOME)/tests/regression/$(PROJECT)
SRCS := $(SRC_DIR)/main.cpp
VX_SRCS := $(SRC_DIR)/kernel.cpp
HDRS := $(SRC_DIR)/common.h
VX_HDRS := $(SRC_DIR)/common.h
KERNEL_LIB := vortex2

include ../common.mk

# Keep the red-team regression as the default.  These targets rebuild the same
# benchmark with a one-entry secure reservation in the two-entry attack bank.
.PHONY: run-defense-simx run-defense-rtlsim
run-defense-simx:
	$(MAKE) CONFIGS="$(CONFIGS) -DVX_CFG_MSHR_QUOTA_ENABLE -DVX_CFG_SECURE_L2_MSHR_RESERVATION=1" run-simx

run-defense-rtlsim:
	$(MAKE) CONFIGS="$(CONFIGS) -DVX_CFG_MSHR_QUOTA_ENABLE -DVX_CFG_SECURE_L2_MSHR_RESERVATION=1" run-rtlsim
