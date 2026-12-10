/* Driver specs of alm-elf, the bare-metal Alm target.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   The program supplies its start file, its library and its layout, as
   the tests in asc2-tests do with start.o and firmware.ld.  The driver
   links with ld.lld, through the target helper alm-elf/bin/ld, and puts libgcc after the
   objects: LIB_SPEC is empty, so the default sequence %G %L %G names
   -lgcc twice and nothing between.  -nostdlib or -nodefaultlibs leaves
   it out.  */

#undef  STARTFILE_SPEC
#define STARTFILE_SPEC ""

#undef  ENDFILE_SPEC
#define ENDFILE_SPEC ""

#undef  LIB_SPEC
#define LIB_SPEC ""

#undef  LINK_SPEC
#define LINK_SPEC "%{static:-Bstatic}"
