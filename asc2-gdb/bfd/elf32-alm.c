/* The ELF target vector of Alm, the instruction set of the Almurut II SoC.

   This file is part of the Alm port of BFD.  It is free software under
   the GNU General Public License, version 3 or later, as BFD is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "sysdep.h"
#include "bfd.h"
#include "libiberty.h"
#include "libbfd.h"
#include "elf-bfd.h"

#include "elf/alm.h"

/* An Alm ELF is 32-bit and little-endian, with the machine EM_ALM.  An
   object file has RELA relocations, which the vector applies as ld.lld
   does: a word of data takes a whole address, and an instruction takes
   16 bits of one in its immediate value, bits 31:16 of the word.  A
   jump counts its target in words from itself.  GDB applies them when
   it reads the debug information of an object file that is not linked.  */

static bfd_reloc_status_type alm_elf_rel16_reloc
  (bfd *, arelent *, asymbol *, void *, asection *, bfd *, char **);

static reloc_howto_type alm_elf_howto_table[] =
{
  HOWTO (R_ALM_NONE,		/* type */
	 0,			/* rightshift */
	 0,			/* size */
	 0,			/* bitsize */
	 false,			/* pc_relative */
	 0,			/* bitpos */
	 complain_overflow_dont,/* complain_on_overflow */
	 bfd_elf_generic_reloc,	/* special_function */
	 "R_ALM_NONE",		/* name */
	 false,			/* partial_inplace */
	 0,			/* src_mask */
	 0,			/* dst_mask */
	 false),		/* pcrel_offset */

  HOWTO (R_ALM_32,		/* type */
	 0,			/* rightshift */
	 4,			/* size */
	 32,			/* bitsize */
	 false,			/* pc_relative */
	 0,			/* bitpos */
	 complain_overflow_dont,/* complain_on_overflow */
	 bfd_elf_generic_reloc,	/* special_function */
	 "R_ALM_32",		/* name */
	 false,			/* partial_inplace */
	 0,			/* src_mask */
	 0xffffffff,		/* dst_mask */
	 false),		/* pcrel_offset */

  /* The low half, with no check: `lih' writes the high half after it.  */
  HOWTO (R_ALM_LO16,		/* type */
	 0,			/* rightshift */
	 4,			/* size */
	 16,			/* bitsize */
	 false,			/* pc_relative */
	 16,			/* bitpos */
	 complain_overflow_dont,/* complain_on_overflow */
	 bfd_elf_generic_reloc,	/* special_function */
	 "R_ALM_LO16",		/* name */
	 false,			/* partial_inplace */
	 0,			/* src_mask */
	 0xffff0000,		/* dst_mask */
	 false),		/* pcrel_offset */

  /* The high half, with no carry from the low one: `li' and `lih' write
     the two halves of a register, and neither adds to the other.  */
  HOWTO (R_ALM_HI16,		/* type */
	 16,			/* rightshift */
	 4,			/* size */
	 16,			/* bitsize */
	 false,			/* pc_relative */
	 16,			/* bitpos */
	 complain_overflow_dont,/* complain_on_overflow */
	 bfd_elf_generic_reloc,	/* special_function */
	 "R_ALM_HI16",		/* name */
	 false,			/* partial_inplace */
	 0,			/* src_mask */
	 0xffff0000,		/* dst_mask */
	 false),		/* pcrel_offset */

  /* The distance to the target in words, which must fit in 16 bits with
     a sign.  alm_elf_rel16_reloc applies it.  */
  HOWTO (R_ALM_REL16,		/* type */
	 2,			/* rightshift */
	 4,			/* size */
	 16,			/* bitsize */
	 true,			/* pc_relative */
	 16,			/* bitpos */
	 complain_overflow_signed,/* complain_on_overflow */
	 alm_elf_rel16_reloc,	/* special_function */
	 "R_ALM_REL16",		/* name */
	 false,			/* partial_inplace */
	 0,			/* src_mask */
	 0xffff0000,		/* dst_mask */
	 true),			/* pcrel_offset */
};

/* Applies R_ALM_REL16 as ld.lld does, which the generic function cannot:
   a target that is not a multiple of 4 bytes away is refused, where the
   shift would drop the low bits, and a jump or `call' to an undefined weak
   symbol goes to the next instruction.  Such a function is 0, which a
   jump far from 0 does not reach; a program tests its address before it
   calls it, as in `if (f) f ();', so the call is never made.  A record
   for a relocatable link is left to the generic function.  */

static bfd_reloc_status_type
alm_elf_rel16_reloc (bfd *abfd, arelent *reloc_entry, asymbol *symbol,
		     void *data, asection *input_section, bfd *output_bfd,
		     char **error_message)
{
  bfd_size_type octets;
  bfd_vma relocation;
  bfd_signed_vma words;
  bfd_vma insn;

  if (output_bfd != NULL)
    return bfd_elf_generic_reloc (abfd, reloc_entry, symbol, data,
				  input_section, output_bfd, error_message);

  octets = reloc_entry->address * bfd_octets_per_byte (abfd, input_section);
  if (!bfd_reloc_offset_in_range (reloc_entry->howto, abfd, input_section,
				  octets))
    return bfd_reloc_outofrange;

  if (bfd_is_und_section (symbol->section))
    {
      if ((symbol->flags & BSF_WEAK) == 0)
	return bfd_reloc_undefined;
      relocation = 4;
    }
  else
    relocation = (symbol->value
		  + symbol->section->output_section->vma
		  + symbol->section->output_offset
		  + reloc_entry->addend
		  - input_section->output_section->vma
		  - input_section->output_offset
		  - reloc_entry->address);

  if ((relocation & 3) != 0)
    {
      *error_message = (char *) _("the target is not a multiple of 4 bytes "
				  "away");
      return bfd_reloc_dangerous;
    }

  /* The distance is a multiple of 4, so the division is exact.  */
  words = (bfd_signed_vma) relocation / 4;
  if (words < -0x8000 || words > 0x7fff)
    return bfd_reloc_overflow;

  insn = bfd_get_32 (abfd, (bfd_byte *) data + octets);
  insn = (insn & 0xffff) | ((bfd_vma) words & 0xffff) << 16;
  bfd_put_32 (abfd, insn, (bfd_byte *) data + octets);
  return bfd_reloc_ok;
}

/* The relocations of BFD that an Alm relocation stands for.  */

static const struct
{
  bfd_reloc_code_real_type bfd_reloc_val;
  unsigned int alm_reloc_val;
} alm_reloc_map[] =
{
  { BFD_RELOC_NONE,		R_ALM_NONE },
  { BFD_RELOC_32,		R_ALM_32 },
  { BFD_RELOC_LO16,		R_ALM_LO16 },
  { BFD_RELOC_HI16,		R_ALM_HI16 },
  { BFD_RELOC_16_PCREL_S2,	R_ALM_REL16 },
};

static reloc_howto_type *
alm_reloc_type_lookup (bfd *abfd ATTRIBUTE_UNUSED,
		       bfd_reloc_code_real_type code)
{
  unsigned int i;

  for (i = 0; i < ARRAY_SIZE (alm_reloc_map); i++)
    if (alm_reloc_map[i].bfd_reloc_val == code)
      return &alm_elf_howto_table[alm_reloc_map[i].alm_reloc_val];

  return NULL;
}

static reloc_howto_type *
alm_reloc_name_lookup (bfd *abfd ATTRIBUTE_UNUSED, const char *r_name)
{
  unsigned int i;

  for (i = 0; i < ARRAY_SIZE (alm_elf_howto_table); i++)
    if (strcasecmp (alm_elf_howto_table[i].name, r_name) == 0)
      return &alm_elf_howto_table[i];

  return NULL;
}

static bool
alm_info_to_howto_rela (bfd *abfd, arelent *cache_ptr,
			Elf_Internal_Rela *dst)
{
  unsigned int r_type = ELF32_R_TYPE (dst->r_info);

  if (r_type >= (unsigned int) R_ALM_max)
    {
      /* xgettext:c-format */
      _bfd_error_handler (_("%pB: unsupported relocation type %#x"),
			  abfd, r_type);
      cache_ptr->howto = NULL;
      bfd_set_error (bfd_error_bad_value);
      return false;
    }

  cache_ptr->howto = &alm_elf_howto_table[r_type];
  return true;
}

#define ELF_ARCH			bfd_arch_alm
#define ELF_MACHINE_CODE		EM_ALM
#define ELF_MAXPAGESIZE			0x1000

#define TARGET_LITTLE_SYM		alm_elf32_vec
#define TARGET_LITTLE_NAME		"elf32-alm"

#define elf_info_to_howto		alm_info_to_howto_rela
#define elf_info_to_howto_rel		NULL

#define bfd_elf32_bfd_reloc_type_lookup	alm_reloc_type_lookup
#define bfd_elf32_bfd_reloc_name_lookup	alm_reloc_name_lookup

#define elf_backend_may_use_rel_p	0
#define elf_backend_may_use_rela_p	1
#define elf_backend_default_use_rela_p	1

#include "elf32-target.h"
