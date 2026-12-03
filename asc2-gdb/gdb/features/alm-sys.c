/* THIS FILE IS GENERATED.  -*- buffer-read-only: t -*- vi:set ro:
  Original: alm-sys.xml */

#include "gdbsupport/tdesc.h"

static int
create_feature_alm_sys (struct target_desc *result, long regnum)
{
  struct tdesc_feature *feature;

  feature = tdesc_create_feature (result, "org.asc2.alm.sys");
  tdesc_type_with_fields *type_with_fields;
  type_with_fields = tdesc_create_flags (feature, "alm_ctrl", 4);
  tdesc_add_flag (type_with_fields, 0, "P");
  tdesc_add_flag (type_with_fields, 1, "S");
  tdesc_add_flag (type_with_fields, 2, "F");
  tdesc_add_flag (type_with_fields, 3, "T");
  tdesc_add_flag (type_with_fields, 4, "C");
  tdesc_add_flag (type_with_fields, 5, "A");

  type_with_fields = tdesc_create_flags (feature, "alm_saved_flags", 4);
  tdesc_add_flag (type_with_fields, 0, "C");
  tdesc_add_flag (type_with_fields, 1, "Z");
  tdesc_add_flag (type_with_fields, 2, "S");
  tdesc_add_flag (type_with_fields, 3, "O");
  tdesc_add_flag (type_with_fields, 4, "I");
  tdesc_add_flag (type_with_fields, 5, "U");

  type_with_fields = tdesc_create_struct (feature, "alm_cause");
  tdesc_set_struct_size (type_with_fields, 4);
  tdesc_add_bitfield (type_with_fields, "V", 0, 7);
  tdesc_add_bitfield (type_with_fields, "N", 8, 15);
  tdesc_add_flag (type_with_fields, 16, "P");
  tdesc_add_flag (type_with_fields, 17, "W");
  tdesc_add_flag (type_with_fields, 18, "U");
  tdesc_add_flag (type_with_fields, 19, "F");
  tdesc_add_bitfield (type_with_fields, "L", 20, 21);
  tdesc_add_flag (type_with_fields, 22, "M");
  tdesc_add_bitfield (type_with_fields, "S", 24, 26);

  regnum = 16;
  tdesc_create_reg (feature, "cr0", regnum++, 1, "system", 32, "alm_ctrl");
  tdesc_create_reg (feature, "cr1", regnum++, 1, "system", 32, "code_ptr");
  tdesc_create_reg (feature, "cr2", regnum++, 1, "system", 32, "data_ptr");
  tdesc_create_reg (feature, "cr3", regnum++, 1, "system", 32, "uint32");
  tdesc_create_reg (feature, "cr4", regnum++, 1, "system", 32, "alm_saved_flags");
  tdesc_create_reg (feature, "cr5", regnum++, 1, "system", 32, "alm_cause");
  tdesc_create_reg (feature, "cr6", regnum++, 1, "system", 32, "data_ptr");
  tdesc_create_reg (feature, "cr7", regnum++, 0, "system", 32, "uint32");
  tdesc_create_reg (feature, "cr8", regnum++, 0, "system", 32, "uint32");
  tdesc_create_reg (feature, "ksp", regnum++, 1, "system", 32, "data_ptr");
  return regnum;
}
