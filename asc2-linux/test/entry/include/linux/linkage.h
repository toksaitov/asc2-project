/*
    The words of the kernel's linux/linkage.h that head.S and entry.S use, as
    `asa` takes them: a label that other files see. A semicolon ends a line
    for kasm2asa.py.
*/

#define SYM_L_GLOBAL

#define SYM_CODE_START(name) .global name ; name:
#define SYM_FUNC_START(name) .global name ; name:
#define SYM_INNER_LABEL(name, linkage) .global name ; name:
#define SYM_CODE_END(name)
#define SYM_FUNC_END(name)
