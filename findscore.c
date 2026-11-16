/*
 * findscore.c: Rog-O-Matic XIV (CMU) Sun Jul  6 20:13:19 1986 - mlm
 * Copyright (C) 1985 by A. Appel, G. Jacobson, L. Hamey, and M. Mauldin
 *
 * Read the Rogue scoreboard to determine a goal score.
 *
 * EDITLOG
 *	LastEditDate = Sun Jul  6 20:13:19 1986 - Michael Mauldin
 *	LastFileName = /usre3/mlm/src/rog/ver14/findscore.c
 *
 * HISTORY
 *  6-Jul-86  Michael Mauldin (mlm) at Carnegie-Mellon University
 *	Created.
 */

# include <stdio.h>
# include <string.h>
# include "install.h"
# define TEMPFL "/tmp/RscoreXXXXXX"
# define ISDIGIT(c) ((c) >= '0' && (c) <= '9')

findscore (rogue, roguename)
register char *rogue, *roguename;
{ register int score, best = -1;
  char cmd[100], buffer[BUFSIZ];
  register char *s;
  char tmpfname[18] = TEMPFL;
  FILE *tmpfil;
  int fd;

  static char ok[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                     "0123456789/._-";

  fd = mkstemp(tmpfname);

  /* Not if it will not fit, nor if the shell would read more into it */
  if (fd > 0 && strlen (rogue) < sizeof (cmd) - 26 &&
      rogue[strspn (rogue, ok)] == '\0')
  {
  /* Run 'rogue -s', and put the scores into a temp file; a bare name is */
  /* in this directory, as when we run it, not on the PATH */
  sprintf (cmd, "%s%s -s >%s", strchr (rogue, '/') ? "" : "./", rogue, tmpfname);
  system (cmd);
  }

  /* If no temp file created, return default score */
  if (fd <= 0 || (tmpfil = fdopen(fd,"r")) == NULL)
    return (best); 

  /* Skip to the line starting with 'Rank...'. */
  /* or "   Score" for version 5.4 */
  while (fgets (buffer, BUFSIZ, tmpfil) != NULL)
    if (stlmatch (buffer, "Rank") ||
        stlmatch (buffer, "   Score")) break;

  if (! feof (tmpfil)) 
  { while (fgets (buffer, BUFSIZ, tmpfil) != NULL)
    { s = buffer;				/* point s at buffer */
      while (*s == ' ' || *s == '\t') s++;	/* Skip to rank */
      while (ISDIGIT (*s)) s++;			/* Skip over rank */
      while (*s == ' ' || *s == '\t') s++;	/* Skip to score */
      score = atoi (s);				/* Read score */
      while (ISDIGIT (*s)) s++;			/* Skip over score */
      while (*s == ' ' || *s == '\t') s++;	/* Skip to player */

      if (stlmatch (s, roguename))		/* Found our heros name */
      { if (best < 0) best = score;		/* Rogy is on top! */
	break;					/* 'best' is now target */
      }

      if (score < BOGUS && 
	  (score < best || best < 0))		/* Save smallest score */
        best = score;				/*  above Rogy's score */
    }
  }

  unlink (tmpfname); 

  /* Don't quit for very small scores, it's not worth it */
  if (best < 2000) best = -1;

  return (best);
}
