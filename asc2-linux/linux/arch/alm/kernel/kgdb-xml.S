/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The target description that kgdb sends GDB with qXfer, the files of
 * gdb-xml/ as strings that end in a NUL.
 */

	.section .rodata

	.globl alm_xml_target
alm_xml_target:
	.incbin "gdb-xml/target.xml"
	.byte 0

	.globl alm_xml_core
alm_xml_core:
	.incbin "gdb-xml/alm-core.xml"
	.byte 0

	.globl alm_xml_sys
alm_xml_sys:
	.incbin "gdb-xml/alm-sys.xml"
	.byte 0

	.globl alm_xml_dot
alm_xml_dot:
	.incbin "gdb-xml/alm-dot.xml"
	.byte 0
