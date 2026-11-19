/*
 * monsters.c: Rog-O-Matic XIV (CMU) Tue Mar 19 21:39:44 1985 - mlm
 * Copyright (C) 1985 by A. Appel, G. Jacobson, L. Hamey, and M. Mauldin
 *
 * This file contains all of the monster specific functions.
 */

# include <stdio.h>
# include <ctype.h>
# include <curses.h>
# include "types.h"
# include "globals.h"

# define ADJACENT(m) (max (abs (mlist[m].mrow - atrow),\
			   abs (mlist[m].mcol - atcol)) == 1)

/*
 * monname: Return a monster name given letter '@ABC..Z'
 */

char *monname (m)
char m;
{ register int i = m-'A'+1;

  if (i < 0 || i > 26) i = 0;		/* Not a monster letter, say "it" */
  return (monhist[monindex[i]].m_name);
}

/*
 * addmonster: add a monster to this level. Remove any monsters on the
 * list which are in the same square.
 */

addmonster (ch, r, c, quiescence)
char  ch;
int   r, c, quiescence;
{ char *monster = monname (ch);

  if (r > 1 || c > 3)
  { if (isholder (monster)) quiescence = AWAKE;
    deletemonster (r, c);
    mlist[mlistlen].chr = ch;
    mlist[mlistlen].mrow = r;
    mlist[mlistlen].mcol = c;
    mlist[mlistlen].q = quiescence;
    if (++mlistlen >= MAXMONST) dwait (D_FATAL, "Too many monsters");
    setrc (MONSTER, r, c);
    lyinginwait = 0;
    new_arch = 1;

    /* If we can see it, it is not really invisible */
    if (stlmatch (monster, "invisible") || streq (monster, "phantom"))
      beingstalked = 0;
  }
}

/*
 * deletemonster: remove a monster from the list at location (row, col).
 */

deletemonster (r, c)
int   r, c;
{ int   i;

  new_arch = 1;
  unsetrc (MONSTER, r, c);

  for (i = 0; i < mlistlen; ++i)
    if (mlist[i].mcol == c && mlist[i].mrow == r)
    { mlist[i] = mlist[--mlistlen]; i--; }
}

/*
 * monsterq: How awake is the monster we have at r,c?  NONE if none.
 */

monsterq (r, c)
int   r, c;
{ int   i;

  for (i = 0; i < mlistlen; ++i)
    if (mlist[i].mcol == c && mlist[i].mrow == r)
      return (mlist[i].q);

  return (NONE);
}

/*
 * sleepingeye: Is there an eye (isfreezer) not known to be awake on (r,c)?
 */

sleepingeye (r, c)
int   r, c;
{ int   i;

  for (i = 0; i < mlistlen; ++i)
    if (mlist[i].mcol == c && mlist[i].mrow == r)
      return (mlist[i].q != AWAKE && isfreezer (monname (mlist[i].chr)));

  return (0);
}

/*
 * wakeadjacent: Something we cannot see for what it is attacked us:
 * any monster next to us may have done it.
 */

wakeadjacent ()
{ register int m;

  for (m = 0; m < mlistlen; ++m)
    if (ADJACENT (m) && mlist[m].q != AWAKE)
    { mlist[m].q = AWAKE;
      setrc (EVERCLR, mlist[m].mrow, mlist[m].mcol);
    }
}

/*
 * dumpmonsters: (debugging) dump the list of monsters on this level.
 */

dumpmonster ()
{ int   i;
  at (1, 0);
  for (i = 0; i < mlistlen; ++i)
    printw ("%s at %d,%d(%c) \n",
            mlist[i].q == AWAKE ? "alert" : 
              mlist[i].q == ASLEEP ? "sleeping" :
              mlist[i].q == HELD ? "held" : "unknown",
            mlist[i].mrow, mlist[i].mcol,
            mlist[i].chr);
  printw ("You are at %d,%d.", atrow, atcol);
  at (row, col);
}

/*
 * sleepmonster: Turn all unknown monsters into sleeping monsters.
 * This routine is called after we have executed a command, so if
 * the value of ASLEEP is not overridden by the monsters movement,
 * it sat still for a turn and must be asleep.
 */

sleepmonster ()
{  register int m;

  for (m = 0; m < mlistlen; ++m)
  { if (mlist[m].q == 0 && ! ADJACENT (m))
    { dwait (D_MONSTER, "Found a sleeping %s at %d,%d",
             monname (mlist[m].chr), mlist[m].mrow, mlist[m].mcol);
      
      mlist[m].q = ASLEEP;
      setrc (SLEEPER, mlist[m].mrow, mlist[m].mcol);
    }
  }
}

/*
 * monstersbeside: how many monsters we know of are next to us.
 */

int monstersbeside ()
{ register int i, n = 0;

  for (i = 0; i < mlistlen; i++)
    if (max (abs (mlist[i].mrow - atrow), abs (mlist[i].mcol - atcol)) == 1) n++;
  return (n);
}

/*
 * monstersnear: how many monsters we know of are within d squares of us.
 */

int monstersnear (d)
int d;
{ register int i, n = 0;

  for (i = 0; i < mlistlen; i++)
    if (max (abs (mlist[i].mrow - atrow), abs (mlist[i].mcol - atcol)) <= d) n++;
  return (n);
}

/*
 * holdmonsters: Mark all close monsters as being held.
 */

holdmonsters ()
{ register int m;

  for (m = 0; m < mlistlen; ++m)
  { if (mlist[m].q == 0 &&
        (max (abs (mlist[m].mrow - atrow),
              abs (mlist[m].mcol - atcol)) < 3))
    { dwait (D_MONSTER, "Holding %s at %d,%d",
             monname (mlist[m].chr), mlist[m].mrow, mlist[m].mcol);
      
      mlist[m].q = HELD;
    }
  }
}

/*
 * wakemonster: Turn monsters into waking monsters
 *
 * dir = 0-7 means wake up adjacent plus monster in that dir
 * dir = 8   means wake up only adjacent monster
 * dir = ALL means wake up all monsters
 * dir = -m  means wake up all adjacent monsters of type m.
 */

wakemonster (dir)
int dir;
{ register int m;

  for (m = 0; m < mlistlen; ++m)
  { if (mlist[m].q != AWAKE &&
        (dir == ALL || 
	 (dir < 0 && ADJACENT(m) && mlist[m].chr == -dir + 'A' - 1) ||
         (dir >= 0 && dir < 8 &&
          mlist[m].mrow == atdrow(dir) && mlist[m].mcol == atdcol(dir))))
    { dwait (D_MONSTER, "Waking up %s at %d,%d",
             monname (mlist[m].chr), mlist[m].mrow, mlist[m].mcol);
      
      mlist[m].q = AWAKE;
      setrc (EVERCLR, mlist[m].mrow, mlist[m].mcol);
    }
  }
}

/*
 * seemonster: Return true if a particular monster is on the monster list.
 */

seemonster (monster)
char *monster;
{ register int m;

  for (m = 0; m < mlistlen; ++m)
    if (streq (monname (mlist[m].chr), monster))
      return (1);

  return (0);
}

/*
 * seeawakemonster: Returns true if there is a particular awake 
 * monster on the monster list.		DR UTexas 26 Jan 84
 */

seeawakemonster (monster)
char *monster;
{ register int m;

  for (m = 0; m < mlistlen; ++m)
   if (streq (monname (mlist[m].chr), monster) && mlist[m].q == AWAKE)
     return (1);

  return (0);
}

/*
 * monsternum: Given a string e.g. "umber hulk", return the monster
 *             number from 0 to 26, e.g. "umber hulk" ==> 21. Zero
 *             is used for unknown monsters (e.g. "it").
 */

monsternum (monster)
char *monster;
{ int m, mh;

  if ((mh = findmonster (monster)) != NONE) 
    for (m=0; m<=26; m++)
      if (monindex[m] == mh) return (m);

  return (0);
}

/* 
 * newmonsterlevel: Starting a new level. Set the initial sleep status of
 * each monster.
 */

newmonsterlevel ()
{ register int m;
  register char *monster;

  for (m=0; m<mlistlen; m++)
  { monster = monname (mlist[m].chr);

    if (streq (monster, "floating eye")   ||
        streq (monster, "leprechaun")     ||
        streq (monster, "nymph")          ||
        version != RV55A && streq (monster, "ice monster"))	/* PC: mean, awake */
      mlist[m].q = ASLEEP;
    else
      mlist[m].q = 0;
  }
}

/* 
 * isholder: Return true if the monster can hold us.
 */

isholder (monster)
register char *monster;
{ 
  return (streq (monster, "venus flytrap") || streq (monster, "violet fungi"));
}

/*
 * isfreezer: Return true if each hit of the monster holds us where we
 * stand: the floating eye up to Rogue 5.2, the ice monster in Rogue 5.3
 * and 5.4 (5.3 made the eye an emu; PC Rogue's ice monster freezes us
 * only with its breath, for at most twenty turns, and its blows free us).
 * Each hit adds two or three turns, and from Rogue 4.22 on a hero who is
 * held is no longer running, so it hits him with four more to hit: from
 * armor class 6 on, two holds in three last until we starve or, in 5.3
 * and 5.4, die of hypothermia.
 */

isfreezer (monster)
register char *monster;
{
  if (version < RV53A) return (streq (monster, "floating eye"));
  return (version != RV55A && streq (monster, "ice monster"));
}
