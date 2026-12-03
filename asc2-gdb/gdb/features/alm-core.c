/* THIS FILE IS GENERATED.  -*- buffer-read-only: t -*- vi:set ro:
  Original: alm-core.xml */

#include "gdbsupport/tdesc.h"

static int
create_feature_alm_core (struct target_desc *result, long regnum)
{
  struct tdesc_feature *feature;

  feature = tdesc_create_feature (result, "org.asc2.alm.core");
  tdesc_type_with_fields *type_with_fields;
  type_with_fields = tdesc_create_flags (feature, "alm_flags", 4);
  tdesc_add_flag (type_with_fields, 0, "C");
  tdesc_add_flag (type_with_fields, 1, "Z");
  tdesc_add_flag (type_with_fields, 2, "S");
  tdesc_add_flag (type_with_fields, 3, "O");
  tdesc_add_flag (type_with_fields, 4, "I");
  tdesc_add_flag (type_with_fields, 5, "U");

  tdesc_create_reg (feature, "r0", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "r1", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "r2", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "r3", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "r4", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "r5", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "r6", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "r7", regnum++, 1, NULL, 32, "int32");
  tdesc_create_reg (feature, "fp", regnum++, 1, NULL, 32, "data_ptr");
  tdesc_create_reg (feature, "sp", regnum++, 1, NULL, 32, "data_ptr");
  tdesc_create_reg (feature, "lr", regnum++, 1, NULL, 32, "code_ptr");
  tdesc_create_reg (feature, "ip", regnum++, 1, NULL, 32, "code_ptr");
  tdesc_create_reg (feature, "flags", regnum++, 1, NULL, 32, "alm_flags");
  return regnum;
}
