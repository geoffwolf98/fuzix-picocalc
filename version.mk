#
#	Fuzix version
#
export VERSION = 0.5
export SUBVERSION = ""
# A platform can have releases of its own, uname -v shows it. At most 7 characters
FUZIX_RELEASE := $(wildcard $(dir $(lastword $(MAKEFILE_LIST)))Kernel/platform/platform-$(TARGET)/RELEASE)
ifneq ($(FUZIX_RELEASE),)
export SUBVERSION = "$(shell cut -c1-7 $(FUZIX_RELEASE))"
endif
