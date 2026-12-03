# The Almurut II SoC as a machine of QEMU: qemu-system-alm.
#
# SPDX-License-Identifier: GPL-2.0-or-later
TARGET_ARCH=alm
TARGET_XML_FILES= alm-core.xml alm-sys.xml alm-dot.xml
TARGET_LONG_BITS=32
TARGET_NOT_USING_LEGACY_LDST_PHYS_API=y
TARGET_NOT_USING_LEGACY_NATIVE_ENDIAN_API=y
