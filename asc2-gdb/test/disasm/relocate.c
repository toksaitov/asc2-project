/* Relocates the sections of an object file through the howtos of BFD, as
   GDB does for an object that is not linked, with each section at the
   address that ld.lld gave it in an ELF linked from the same object, and
   compares the words with those of the ELF.

       relocate OBJECT ELF

   It prints each relocation that BFD refuses and each word that differs,
   then the counts, and exits 1 on a refusal or a difference.  The word of a
   refused relocation is not compared: ld.lld writes one only with
   --noinhibit-exec, which makes its errors warnings.

   It is built on libbfd of the GDB build.  This file is part of the Alm
   port of GDB.  SPDX-License-Identifier: GPL-3.0-or-later  */

#define PACKAGE "relocate"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bfd.h"

static bfd *
open_object (const char *path)
{
  bfd *abfd = bfd_openr (path, NULL);

  if (abfd == NULL || !bfd_check_format (abfd, bfd_object))
    {
      fprintf (stderr, "relocate: Failed to open '%s': %s\n", path,
	       bfd_errmsg (bfd_get_error ()));
      exit (1);
    }
  return abfd;
}

static void *
read_section (bfd *abfd, asection *sec)
{
  bfd_size_type size = bfd_section_size (sec);
  void *data = malloc (size > 0 ? size : 1);

  if (data == NULL || !bfd_get_section_contents (abfd, sec, data, 0, size))
    {
      fprintf (stderr, "relocate: Failed to read '%s' of '%s'\n",
	       bfd_section_name (sec), bfd_get_filename (abfd));
      exit (1);
    }
  return data;
}

static const char *
refusal (bfd_reloc_status_type status, const char *message)
{
  switch (status)
    {
    case bfd_reloc_overflow:
      return "the target is out of range";
    case bfd_reloc_outofrange:
      return "the place is outside its section";
    case bfd_reloc_undefined:
      return "the symbol is undefined";
    case bfd_reloc_dangerous:
      return message;
    default:
      return "refused";
    }
}

/* Applies the relocations of one section of OBJECT and compares its words
   with those of the section of the same name in ELF.  */

static void
check_section (bfd *object, asection *sec, asymbol **symbols, bfd *elf,
	       int *relocs, int *words, int *refused, int *diffs)
{
  asection *linked = bfd_get_section_by_name (elf, bfd_section_name (sec));
  bfd_size_type size = bfd_section_size (sec);
  bfd_byte *data = read_section (object, sec);
  bfd_byte *want = read_section (elf, linked);
  char *skip = calloc (size / 4 + 1, 1);
  long bound = bfd_get_reloc_upper_bound (object, sec);
  arelent **rels = malloc (bound > 0 ? bound : 1);
  long count, i;
  bfd_size_type off;

  if (skip == NULL || rels == NULL || bound < 0
      || (count = bfd_canonicalize_reloc (object, sec, rels, symbols)) < 0)
    {
      fprintf (stderr, "relocate: Failed to read the relocations of '%s'\n",
	       bfd_section_name (sec));
      exit (1);
    }

  for (i = 0; i < count; i++)
    {
      arelent *r = rels[i];
      char *message = NULL;
      bfd_reloc_status_type status;

      status = bfd_perform_relocation (object, r, data, sec, NULL, &message);
      (*relocs)++;
      if (status == bfd_reloc_ok)
	continue;
      printf ("relocate: %s+0x%lx %s against %s: %s\n",
	      bfd_section_name (sec), (unsigned long) r->address,
	      r->howto->name, bfd_asymbol_name (*r->sym_ptr_ptr),
	      refusal (status, message));
      (*refused)++;
      if (r->address / 4 < size / 4)
	skip[r->address / 4] = 1;
    }

  /* ld.lld appends a thunk for a jump that does not reach to the end of
     the section, so the linked section may be longer.  */
  if (bfd_section_size (linked) < size)
    {
      printf ("relocate: %s: %lu bytes, %lu in '%s'\n",
	      bfd_section_name (sec), (unsigned long) size,
	      (unsigned long) bfd_section_size (linked),
	      bfd_get_filename (elf));
      (*diffs)++;
    }
  else
    for (off = 0; off + 4 <= size; off += 4)
      {
	bfd_vma got = bfd_get_32 (object, data + off);
	bfd_vma lld = bfd_get_32 (elf, want + off);

	if (skip[off / 4])
	  continue;
	(*words)++;
	if (got != lld)
	  {
	    printf ("relocate: %s+0x%lx: bfd 0x%08lx, ld.lld 0x%08lx\n",
		    bfd_section_name (sec), (unsigned long) off,
		    (unsigned long) got, (unsigned long) lld);
	    (*diffs)++;
	  }
      }

  free (rels);
  free (skip);
  free (want);
  free (data);
}

int
main (int argc, char **argv)
{
  bfd *object, *elf;
  asection *sec;
  asymbol **symbols;
  long bound;
  int sections = 0, relocs = 0, words = 0, refused = 0, diffs = 0;
  const char *name;

  if (argc != 3)
    {
      fprintf (stderr, "usage: relocate OBJECT ELF\n");
      return 1;
    }
  bfd_init ();
  object = open_object (argv[1]);
  elf = open_object (argv[2]);

  /* Each section of the object is its own output section, as GDB makes
     it, at the address of the linked section of its name.  */
  for (sec = object->sections; sec != NULL; sec = sec->next)
    {
      asection *linked;

      sec->output_section = sec;
      sec->output_offset = 0;
      if ((sec->flags & SEC_ALLOC) == 0)
	continue;
      linked = bfd_get_section_by_name (elf, bfd_section_name (sec));
      if (linked == NULL)
	{
	  fprintf (stderr, "relocate: Failed to find '%s' in '%s'\n",
		   bfd_section_name (sec), argv[2]);
	  return 1;
	}
      bfd_set_section_vma (sec, bfd_section_vma (linked));
    }

  bound = bfd_get_symtab_upper_bound (object);
  symbols = malloc (bound > 0 ? bound : 1);
  if (bound < 0 || symbols == NULL
      || bfd_canonicalize_symtab (object, symbols) < 0)
    {
      fprintf (stderr, "relocate: Failed to read the symbols of '%s'\n",
	       argv[1]);
      return 1;
    }

  for (sec = object->sections; sec != NULL; sec = sec->next)
    {
      flagword need = SEC_ALLOC | SEC_RELOC | SEC_HAS_CONTENTS;

      if ((sec->flags & need) != need)
	continue;
      check_section (object, sec, symbols, elf, &relocs, &words, &refused,
		     &diffs);
      sections++;
    }

  name = strrchr (argv[1], '/');
  name = name != NULL ? name + 1 : argv[1];
  printf ("%s: %d relocations and %d words in %d sections, %d refused, "
	  "%d differences\n", name, relocs, words, sections, refused, diffs);

  free (symbols);
  bfd_close (elf);
  bfd_close (object);
  return refused > 0 || diffs > 0 || relocs == 0 ? 1 : 0;
}
