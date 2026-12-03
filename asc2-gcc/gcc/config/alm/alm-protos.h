/* Prototypes of the functions of alm.cc that the rest of the port calls.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#ifndef GCC_ALM_PROTOS_H
#define GCC_ALM_PROTOS_H

extern HOST_WIDE_INT alm_initial_elimination_offset (int, int);
extern void alm_expand_prologue (void);
extern void alm_expand_epilogue (void);
extern void alm_output_labelref (FILE *, const char *);
extern rtx alm_return_addr (int, rtx);

#endif /* GCC_ALM_PROTOS_H */
