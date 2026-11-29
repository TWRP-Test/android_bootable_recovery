# Include after vendor/twrp/config/BoardConfigSoong.mk from BoardConfig.mk.
# Keep the feature opt-in and export only the inputs its Soong hook consumes.
SOONG_CONFIG_NAMESPACES += twrpVarsPlugin
SOONG_CONFIG_twrpVarsPlugin += TW_INCLUDE_FTPFS TW_INCLUDE_WIFI TARGET_ARCH
SOONG_CONFIG_twrpVarsPlugin_TW_INCLUDE_FTPFS := $(TW_INCLUDE_FTPFS)
SOONG_CONFIG_twrpVarsPlugin_TW_INCLUDE_WIFI := $(TW_INCLUDE_WIFI)
SOONG_CONFIG_twrpVarsPlugin_TARGET_ARCH := $(TARGET_ARCH)
