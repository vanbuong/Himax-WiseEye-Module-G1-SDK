override SCENARIO_APP_SUPPORT_LIST := $(APP_TYPE)

##############################################################
## mailbox_pingpong (CM55M side)
##
## Minimal dual-core demo: CM55M releases CM55S, then the two
## cores exchange PING/PONG messages through the HW mailbox
## (doorbell IRQs + share-data registers + HW mutex).
##
## Build from the top-level makefile with:
##   CORE_SETTING = DUAL_CORE
##   APP_TYPE     = mailbox_pingpong
##############################################################

ifneq ($(CORE_SETTING), DUAL_CORE)
$(error mailbox_pingpong needs CORE_SETTING=DUAL_CORE)
endif

# CIS is only needed because app_api.inc builds the shared app_api sources.
CIS = HM0360_MONO

APPL_DEFINES += -DDBG_MORE

################
## Config APP ##
################
include $(SCENARIO_APP_ROOT)/app_api/app_api.inc
APPL_APP_ROOT = $(SCENARIO_APP_ROOT)/$(APP_TYPE)

APPL_APP_CSRC_LIST = src/app_main.c \
                     src/app_i2c_cmd.c
APPL_APP_CCSRC_LIST =
APPL_APP_INCDIR_LIST = include

APPL_APP_CSRCS = $(addprefix $(APPL_APP_ROOT)/, $(APPL_APP_CSRC_LIST))
APPL_APP_CCSRCS = $(addprefix $(APPL_APP_ROOT)/, $(APPL_APP_CCSRC_LIST))
APPL_APP_INCDIRS = $(addprefix $(APPL_APP_ROOT)/, $(APPL_APP_INCDIR_LIST))

##
# libraries required by the common app_api sources
##
LIB_SEL = pwrmgmt
LIB_SEL += sensordp
LIB_SEL += spi_ptl
LIB_SEL += i2c_comm
LIB_SEL += audio

MID_SEL =

override undefine OS_SEL
override TRUSTZONE := y
override TRUSTZONE_TYPE := security
override TRUSTZONE_FW_TYPE := 1

override EPII_USECASE_SEL := drv_dualcore_cm55m_s_only
APPL_DEFINES += -DWE2_DUAL_CORE

override CIS_SEL := HM_COMMON

ifeq ($(strip $(TOOLCHAIN)), arm)
override LINKER_SCRIPT_FILE := $(SCENARIO_APP_ROOT)/$(APP_TYPE)/TrustZone_S_ONLY.sct
else
override LINKER_SCRIPT_FILE := $(SCENARIO_APP_ROOT)/$(APP_TYPE)/TrustZone_S_ONLY.ld
endif
