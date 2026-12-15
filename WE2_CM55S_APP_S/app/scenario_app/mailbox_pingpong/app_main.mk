override SCENARIO_APP_SUPPORT_LIST := $(APP_TYPE)

##############################################################
## mailbox_pingpong (CM55S side)
##
## Answers PING doorbells from CM55M with PONG doorbells, and
## bumps a mailbox-mutex-protected counter shared with CM55M.
## Debug output goes to UART1 (PB6 = RX, PB7 = TX).
##############################################################

APPL_DEFINES += -DDBG_MORE

################
## Config APP ##
################
include $(SCENARIO_APP_ROOT)/app_api/app_api.inc
APPL_APP_ROOT = $(SCENARIO_APP_ROOT)/$(APP_TYPE)

APPL_APP_CSRC_LIST = src/app_main.c
APPL_APP_CCSRC_LIST =
APPL_APP_INCDIR_LIST = include

APPL_APP_CSRCS = $(addprefix $(APPL_APP_ROOT)/, $(APPL_APP_CSRC_LIST))
APPL_APP_CCSRCS = $(addprefix $(APPL_APP_ROOT)/, $(APPL_APP_CCSRC_LIST))
APPL_APP_INCDIRS = $(addprefix $(APPL_APP_ROOT)/, $(APPL_APP_INCDIR_LIST))

LIB_SEL += sensordp
LIB_SEL += spi_ptl
LIB_SEL += i2c_comm

MID_SEL =

override undefine OS_SEL
override TRUSTZONE := y
override TRUSTZONE_TYPE := security
override TRUSTZONE_FW_TYPE := 1
override EPII_USECASE_SEL := drv_dualcore_cm55s_s_only
override CIS_SEL := HM_COMMON
override ALGO_TYPE :=

ifeq ($(strip $(TOOLCHAIN)), arm)
override LINKER_SCRIPT_FILE := $(SCENARIO_APP_ROOT)/$(APP_TYPE)/TrustZone_S_ONLY.sct
else
override LINKER_SCRIPT_FILE := $(SCENARIO_APP_ROOT)/$(APP_TYPE)/TrustZone_S_ONLY.ld
endif
