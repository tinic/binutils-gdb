# MorphOS extensions to PowerPC ELF.
# Copyright (C) 1991-2017 Free Software Foundation, Inc.
# Written by Steve Chamberlain <sac@cygnus.com>
# ELF support by Ian Lance Taylor <ian@cygnus.com>
# MorphOS support by Emmanuel Lesueur <lesueur@club-internet.fr>
# Additional MorphOS support by Harry Sintonen <sintonen@iki.fi>
#
# This file is part of the GNU Binutils.
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin Street - Fifth Floor, Boston,
# MA 02110-1301, USA.

source_em ${srcdir}/emultempl/ppc32elf.em

fragment <<EOF
static bool morphos_resident;
static bool morphos_allow_mixed_sdkid;

static void
gld${EMULATION_NAME}_set_symbols (void)
{
  if (link_info.strip == strip_all)
    {
      link_info.keep_hash = ((struct bfd_hash_table *)
			     xmalloc (sizeof (struct bfd_hash_table)));

      if (! bfd_hash_table_init (link_info.keep_hash, bfd_hash_newfunc, sizeof(struct bfd_hash_entry)))
	fatal ("%P: bfd_hash_table_init failed: %E\n");

      if (bfd_hash_lookup (link_info.keep_hash, "__amigappc__", true, true) == (struct bfd_hash_entry *) NULL
       || bfd_hash_lookup (link_info.keep_hash, "__abox__", true, true) == (struct bfd_hash_entry *) NULL)
	fatal ("%P: bfd_hash_lookup for insertion failed: %E\n");

      link_info.strip = strip_some;
    }
}


/* MorphOS SDK objects carry a release ID in .comment.  Mixing objects
   built with different SDKs is unsafe, especially with libnix.  */
static void
morphos_after_open (void)
{
  char *sdk_id = NULL;
  bfd *missing = NULL;
  bool mixed = false;
  bool libnix = false;

  gld${EMULATION_NAME}_after_open ();
  if (morphos_allow_mixed_sdkid || !bfd_link_executable (&link_info))
    return;

  for (bfd *abfd = link_info.input_bfds; abfd; abfd = abfd->link.next)
    {
      bool code = false;
      bool seen = false;

      if (bfd_get_flavour (abfd) != bfd_target_elf_flavour)
	continue;
      if (abfd->my_archive && !bfd_is_thin_archive (abfd->my_archive))
	{
	  const char *path = bfd_get_filename (abfd->my_archive);
	  size_t len = strlen (path);
	  if (len >= 9 && strcmp (path + len - 9, "/libgcc.a") == 0)
	    continue;
	  if (len >= 14 && strcmp (path + len - 14, "/libnix/libc.a") == 0)
	    libnix = true;
	}

      for (asection *s = abfd->sections; s; s = s->next)
	{
	  if (elf_section_type (s) == SHT_PROGBITS && (s->flags & SEC_CODE))
	    code = true;
	  if (strcmp (s->name, ".comment") != 0 || !s->size)
	    continue;

	  bfd_byte *contents = NULL;
	  if (!bfd_get_full_section_contents (abfd, s, &contents))
	    fatal (_("%P: cannot read %pB(.comment): %E\n"), abfd);
	  const char *ptr = (const char *) contents;
	  const char *end = ptr + s->size;
	  while (ptr < end)
	    {
	      const char *nul = memchr (ptr, 0, end - ptr);
	      if (!nul)
		break;
	      if (startswith (ptr, "MorphOS_SDK: "))
		{
		  const char *id = ptr + 13;
		  if (strcmp (id, "*") == 0)
		    {
		      free (contents);
		      free (sdk_id);
		      return;
		    }
		  seen = true;
		  if (!sdk_id)
		    sdk_id = xstrdup (id);
		  else if (strcmp (sdk_id, id) != 0)
		    {
		      einfo (_("%P: %pB uses MorphOS SDK %s, expected %s\n"),
			     abfd, id, sdk_id);
		      mixed = true;
		    }
		}
	      ptr = nul + 1;
	    }
	  free (contents);
	}
      if (code && !seen)
	missing = abfd;
    }

  if (sdk_id && missing)
    {
      einfo (_("%P: missing MorphOS SDK identification in %pB\n"), missing);
      mixed = true;
    }
  free (sdk_id);
  if (mixed && libnix)
    fatal (_("%P: incompatible MorphOS SDK versions with libnix\n"));
  if (mixed)
    einfo (_("%P: warning: mixing MorphOS SDK versions may cause crashes\n"));
}

static void
morphos_before_allocation (void)
{
  /* Reserve the relocation table for a resident program.  The ELF
     backend fills it once it has visited all data relocations.  */
  if (morphos_resident && bfd_link_executable (&link_info))
    {
      asection *sec = bfd_make_section (link_info.output_bfd, "ddrelocs");
      struct bfd_link_hash_entry *sym
	= bfd_link_hash_lookup (link_info.hash, "__datadata_relocs",
				true, false, false);
      if (!sec || !sym)
	fatal (_("%P: cannot create MorphOS relocation table: %E\n"));
      bfd_set_section_flags (sec, SEC_ALLOC | SEC_LOAD | SEC_READONLY
			     | SEC_DATA | SEC_HAS_CONTENTS);
      sec->output_section = sec;
      sym->type = bfd_link_hash_defined;
      sym->u.def.value = 0;
      sym->u.def.section = sec;
    }
  ppc_before_allocation ();
}
EOF

PARSE_AND_LIST_LONGOPTS=${PARSE_AND_LIST_LONGOPTS}'
  { "flavor", required_argument, NULL, OPTION_FLAVOR },
  { "datadata-reloc", no_argument, NULL, OPTION_AMIGA_DATADATA_RELOC },
  { "allow-mixed-sdkid", no_argument, NULL, OPTION_MORPHOS_ALLOW_MIXED_SDKID },'

PARSE_AND_LIST_ARGS_CASES=${PARSE_AND_LIST_ARGS_CASES}'
    case OPTION_FLAVOR:
      ldfile_add_flavor (optarg);
      break;
    case OPTION_AMIGA_DATADATA_RELOC:
      morphos_resident = true;
      break;
    case OPTION_MORPHOS_ALLOW_MIXED_SDKID:
      morphos_allow_mixed_sdkid = true;
      break;'

PARSE_AND_LIST_OPTIONS=${PARSE_AND_LIST_OPTIONS}'
  fprintf (file, _("  --flavor=DIR                 Select a library subdirectory\n"));
  fprintf (file, _("  --datadata-reloc             Emit resident data relocations\n"));
  fprintf (file, _("  --allow-mixed-sdkid          Skip MorphOS SDK ID checks\n"));'

LDEMUL_SET_SYMBOLS=gld${EMULATION_NAME}_set_symbols
LDEMUL_AFTER_OPEN=morphos_after_open
LDEMUL_BEFORE_ALLOCATION=morphos_before_allocation
