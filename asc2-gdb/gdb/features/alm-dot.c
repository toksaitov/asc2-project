/* THIS FILE IS GENERATED.  -*- buffer-read-only: t -*- vi:set ro:
  Original: alm-dot.xml */

#include "gdbsupport/tdesc.h"

static int
create_feature_alm_dot (struct target_desc *result, long regnum)
{
  struct tdesc_feature *feature;

  feature = tdesc_create_feature (result, "org.asc2.alm.dot");
  tdesc_type *element_type;
  element_type = tdesc_named_type (feature, "int8");
  tdesc_create_vector (feature, "alm_cells", element_type, 4);

  regnum = 32;
  tdesc_create_reg (feature, "w0", regnum++, 1, "vector", 32, "alm_cells");
  tdesc_create_reg (feature, "w1", regnum++, 1, "vector", 32, "alm_cells");
  tdesc_create_reg (feature, "w2", regnum++, 1, "vector", 32, "alm_cells");
  regnum = 36;
  tdesc_create_reg (feature, "x0", regnum++, 1, "vector", 32, "alm_cells");
  tdesc_create_reg (feature, "x1", regnum++, 1, "vector", 32, "alm_cells");
  tdesc_create_reg (feature, "x2", regnum++, 1, "vector", 32, "alm_cells");
  return regnum;
}
