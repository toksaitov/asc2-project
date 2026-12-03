# SPDX-License-Identifier: GPL-2.0

targets += Image

$(obj)/Image: vmlinux FORCE
	$(call if_changed,objcopy)
