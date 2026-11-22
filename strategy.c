/*
 * strategy.c: Rog-O-Matic XIV (CMU) Tue Mar 19 21:49:33 1985 - mlm
 * Copyright (C) 1985 by A. Appel, G. Jacobson, L. Hamey, and M. Mauldin
 *
 * This file contains all of the 'high level intelligence' of Rog-O-Matic. 
 */

# include <stdio.h>
# include <ctype.h>
# include <curses.h>
# include "types.h"
# include "globals.h"
# include "install.h"

/*
 * foughtmonster records whether we engaged in battle recently.  This
 * information is used to tell whether we should sit still, waiting for a
 * confused monster to come back, or to go on about our business.
 * DIDFIGHT is the number of turns to sit still after a battle.
 */

# define DIDFIGHT 3

extern int genericinit(), sleepvalue();	/* From explore.c */

/*
 * strategize: Run through each rule until something fires. Return 1 if an
 * action was taken, otherwise return 0 (and then play will read a command
 * from the user).
 */

int   strategize ()
{
  char msg[128];
  dwait (D_CONTROL, "Strategizing...");

  /* If replaying, instead of making an action, return the old one */
  if (replaying) return (replaycommand ());

  threwjunk = 0;		/* What we threw away last time has come down */

  /*
   * PC Rogue: a scroll of hold monster says nothing, nor does create
   * monster when it can put a monster on a free square beside us (with
   * none free it says "a faint cry of anguish").  Teleportation moves us,
   * and we infer it from that.  So an unknown scroll read with no word,
   * and no monster more beside us, was hold monster (unless what it made
   * is invisible).  With one more beside us it was create monster, if
   * none was near enough to walk up meanwhile; if one was, we cannot tell,
   * and try another of its kind some other time.
   */
  if (version == RV55A && *silentread)
  { if (!streq (lastname, silentread)) ;
    else if (monstersbeside () <= readbeside) infer (rscroll, "hold monster");
    else if (readnear == 0) infer (rscroll, "create monster");
    silentread[0] = '\0';
  }

  /* Clear any messages we printed last turn */
  if (msgonscreen) { at (0,0); clrtoeol (); msgonscreen = 0; at (row,col); }


  /* ----------------------- Production Rules --------------------------- */


  if (!rustseen && (seemonster ("aquator") || seemonster ("rust monster")))
  { rustseen = 1;		/* For plunge: a level to get off */
    newarmor = 1;		/* and handlearmor: a spare to put on */
  }

  if (fightmonster ())          /* We are under attack! */
    return (1);

  if (fightinvisible ())        /* Claude Raines! */
    return (1);

  if (unstick ())		/* Round and round: get out of it */
    return (1);

  if (tomonster ())             /* Go play with the pretty monster */
    return (1);

  if (shootindark ())           /* Shoot arrows in dark rooms */
    return (1);

  if (handleweapon ())		/* Play with the nice sword */
  { dwait (D_BATTLE, "Switching to sword [1]"); return (1); }

  if (light ())			/* Fiat lux! Especially if we lost */
    return (1);			/* a monster from view.		   */

  if (dinnertime ())            /* Soups on! */
    return (1);

  /* 
   * These variables are short term memory.  Slowed and
   * cancelled are fuses which are disabled after a small
   * number of turns.
   */

  lyinginwait = 0;			/* No more monsters to wait for */
  if (foughtmonster) foughtmonster--;	/* Turns since fought monster */
  if (slowed) slowed--; 	        /* Turns since we slowed a monster */
  if (cancelled) cancelled--;		/* Turns since we zapped 'cancel' */
  if (beingheld) beingheld--;		/* Turns since held by a fungus */

  /* ---- End of short term memory modification ---- */

  if (dropjunk ())		/* Send it back */
    return (1);
 
  if (readscroll ())		/* Get out the reading glasses */
    return (1);			  /* Must come before handlearmor() */

  if (handlearmor ())		/* Play dressup */
    return (1);

  if (quaffpotion ())		/* Glug glug glug ... */
    return (1);			  /* Must come before handlering() */

  if (handlering ())		/* We are engaged! */
    return (1);

  if (blinded && grope (50))	/* Who turned out the lights */
  { display ("Blinded, groping..."); return (1); }

  if (aftermelee ())		/* Wait for lingering monsters */
    return (1);

  if (tostuff ())		/* Pick up the play pretty */
    return (1);

  if (restup ())		/* Yawn! */
    return (1);

  if (goupstairs (NOTRUNNING))	/* Up we go! Make sure that we get */
    return (1);			  /* a better rank on the board. */

  if (trywand ())		/* Try to use a wand */
    return (1);

  if (gotowardsgoal ())		/* Keep on trucking */
    return (1);

  if (exploreroom ())		/* Search the room */
    return (1);

  if (archery ())		/* Try to position for fight */
    return (1);

  if (pickupafter ())		/* Look for stuff dropped by arched mon */
    return (1);

  if (plunge ())		/* Plunge mode */
    return (1);

  if (findarrow ())		/* Do we have an unitialized arrow? */
    return (1);

  if (findroom ())		/* Look for another room */
    return (1);

  /* 
   * 'attempt' records the number of times we have completely searched
   * this level for secret doors.  If attempt is greater than 0, then we
   * have failed once to find the stairs and go down.  If this happens
   * three times, there could be amonster sleeping on the stairs.  We set
   * the SLEEPER bit for each square with a sleeping monster.  Go find
   * such a monster and kill it to see whether (s)he was on the stairs).
   */
  
  if (attempt > 2 && makemove (ATTACKSLEEP, genericinit, sleepvalue, REUSE))
  { display ("No stairs, attacking sleeping monster...");
    return (1);
  }

  if (Level>1 && larder>0 && doorexplore ())	/* Grub around */
    return (1);

  if (godownstairs (NOTRUNNING))		/* Down we go! */
    return (1);

  if ((Level<2 || larder<1) && doorexplore())   /* Grub around anyway */
    return (1);

  /* 
   * If we think we are on the stairs, but arent, maybe they were moved
   * (ie we were hallucinating when we saw them last time).
   */
  
  if (on (STAIRS) && (atrow != stairrow || atcol != staircol))
  { dwait (D_ERROR, "Stairs moved!"); unset (STAIRS); findstairs (NONE, NONE); return (1); }

  /* 
   * If we failed to find the stairs, explore each possible secret door
   * another ten times.
   */
  
  while (attempt++ < MAXATTEMPTS)
  { int newsearch = timestosearch + max (3, k_door / 5);
    /* Avoid char overflow */
    attempttosearch = timestosearch;
    timestosearch = min (newsearch, 127);
    sprintf(msg, "Secret door attempt %d, timestosearch %d",
	    attempt, timestosearch);
    display(msg);
    foundnew ();
    if (doorexplore ()) return (1);
  }

  /* 
   * Don't give up, start all over!
   *
   * And if we have read a map of this level, believe it no longer: it
   * has not shown us the way out.  The map of Rogue 3.4 and 3.6 makes a
   * door of every secret door, but one we had seen as a wall is drawn
   * as a wall still.  newlevel forgets the map, and we search again.
   */

  newlevel ();
  display ("I would give up, but I am too stubborn, starting over...");
  return (grope (10));
}

/* How mean an awake floating eye is: above everything, holders too */
# define EYEFIRST	(20000)

/*
 * futileblows: a bow, crossbow or missile in the hand hits for 1d1, and
 * Rogue 3.x takes 7 less our strength from the damage below 7: with
 * strength 6 or less, or a minus on it, our blows do nothing.  Held by a
 * cursed one, we hit a rust monster (whose blows do nothing to a hero
 * with his armor off) thousands of times; Rogue 3.4 and 3.6 never let a
 * hero starve, so we never ate, fainted, and fought on until the game
 * was called hung (seeds 1028194, 1039994, 1090935, 1092342, 1134972 of
 * Rogue 3.6).  So: a weapon that hurts, if we can wield one; our meal if
 * it is due; bolts or arrows from the bow in our hand; the stairs down.
 */

static int futileblows (mdir)
int mdir;
{ int obj;

  if (version > RV36A || currentweapon == NONE ||
      inven[currentweapon].type == hitter ||
      inven[currentweapon].type == wand ||
      1 + wplusdam > 0)
    return (0);

  if (!cursedweapon && (obj = haveweapon (1, NOPRINT)) != NONE &&
      obj != currentweapon && wield (obj))
  { display ("Blows do no harm: wielding"); return (1); }

  if (mealdue () && eat ())
  { display ("Blows do no harm: eating"); return (1); }

  if (wielding (thrower) && (obj = havemissile ()) != NONE &&
      stlmatch (inven[obj].str,
                stlmatch (inven[currentweapon].str, "crossbow") ?
                "crossbow bolt" : "arrow"))
  { display ("Blows do no harm: shooting");
    throw (obj, mdir); return (1); }

  if (godownstairs (RUNNING))
  { display ("Blows do no harm: leaving"); return (1); }

  return (0);
}

/*
 * fightmonster: looks for adjacent monsters. If found, it calls
 * battlestations to prepare for battle otherwise hacks with the 
 * weapon already in hand.
 */

int   fightmonster ()
{ register int i, rr, cc, mdir = NONE, mbad  = NONE, danger = 0;
  int  melee = 0, adjacent = 0, alertmonster = 0;
  int  wanddir = NONE, m = NONE, howmean;
  char mon, monc = ':', *monster;

  /* Check for adjacent monsters */
  for (i = 0; i < mlistlen; i++)
  { rr = mlist[i].mrow; cc = mlist[i].mcol;
    if (max (abs (atrow-rr), abs (atcol-cc)) == 1)
    { if (mlist[i].q != ASLEEP)
      { if (mlist[i].q != HELD || Hp >= Hpmax || !havefood (1))
	{ melee = 1;
	  if (mlist[i].q == AWAKE) alertmonster = 1;
	}
      }
    }
  }
  
  if (!melee) return (0);               /* No one to fight */

  /*
   * PC Rogue's slime divides when we miss it, three times in four, and
   * they come faster than we kill them: with two or more about, go
   * down the stairs if we know them, rather than fight on until we starve.
   */
  if (version == RV55A)
  { int slimes = 0;
    for (i = 0; i < mlistlen; i++) if (mlist[i].chr == 'S') slimes++;
    if (slimes >= 2 && godownstairs (1))
    { display ("Slimes: leaving"); return (1); }
  }

  /* Loop to find worst monster and tally danger & number adjacent */
  for (i = 0; i < mlistlen; i++)
  { rr = mlist[i].mrow; cc = mlist[i].mcol;	/* Monster position */

    /* 
     * If the monster is adjacent and is either awake or
     * we dont know yet whether he is asleep, but we havent
     * see any alert monsters yet.
     */

    if (max (abs (atrow-rr), abs (atcol-cc)) == 1)
    { mon = mlist[i].chr;		/* Record the monster type */
      monster = monname (mon);		/* Record the monster name */
      danger += maxhitchar(mon);	/* Add to the danger */

      /* If he is adjacent, add to the adj count */
      if (onrc (CANGO, rr, atcol) && onrc (CANGO, atrow, cc))
      { adjacent++; howmean = isholder (monster) ? 10000 : avghit(i);
            
        if (mlist[i].q == ASLEEP)
        { howmean = 0;

          /* Never wake an eye for want of anything else to hit */
          if (version < RV42A && streq (monster, "floating eye"))
            howmean = NONE;
        }

        /*
         * An eye that is awake transfixes us each time it attacks,
         * and can keep us that way until we starve.  Kill it first.
         * So with the ice monster of Rogue 5.3 and 5.4 (isfreezer).
         */
        else if (isfreezer (monster))
        { howmean = EYEFIRST;
        }
	/* If he is adjacent and the worst monster yet, save him */
        if (howmean > mbad)
        { wanddir = mdir = direc (rr-atrow, cc-atcol);
          monc = mon; m = i; mbad = howmean;
        }
      }

      /* If we havent yet a line of sight, check this guy out */
      else if (wanddir == NONE)
      { wanddir = direc (rr-atrow, cc-atcol); }

      /* Debugging breakpoint */
      dwait (D_BATTLE, "%c <%d,%d>, danger %d, worst %c(%d,%d), total %d",
             screen[rr][cc], rr-atrow, cc-atcol,
             danger, monc, mdir, mbad, adjacent);
    }
  }

  /*
   * The following variables have now been set:
   *
   * monc:      The letter of the worst monster we can hit
   * mbad:      Relative scale 0 to 26, how bad is (s)he
   * mdir:      Which direction to him/her
   * danger:    How many hit points can (s)he/they do this round?
   * wanddir:   Direction of worst monster, even if we cant move to it.
   */

  /*
   * Check whether the battlestations expert has a suggested action.
   */

  monster = monname (monc);
  if (battlestations (m, monster, mbad, danger, adjacent ? mdir : wanddir,
                      adjacent ? 1 : 2, alertmonster, max (1, adjacent))) 
  { foughtmonster = DIDFIGHT; return (1); }

  /* 
   * If we did not wait for him last turn, and he is not adjacent,
   * let him move to us (otherwise, he gets to hits us first).
   */
  
  if (!lyinginwait && !adjacent)
  { command (T_FIGHTING, "s");
    dwait (D_BATTLE, "Lying in wait...");
    lyinginwait = 1;
    foughtmonster = DIDFIGHT;
    return (1);
  }  

  /* If we are here but have no direction, there was a bug somewhere */
  if (mdir < 0)
  { /*
     * We lay in wait, and no monster moved (addmonster would have
     * stopped the wait): those beside us only diagonally past a corner,
     * where neither of us can strike, did not come round it, and are
     * asleep.  Thought awake, they had us wait, step off to shoot and
     * come back, for good: a troll on a wand (seed 1140509 of PC
     * Rogue), a yeti in a maze (seed 1107570).
     */
    for (i = 0; i < mlistlen; i++)
    { rr = mlist[i].mrow; cc = mlist[i].mcol;
      if (max (abs (atrow-rr), abs (atcol-cc)) == 1 &&
          mlist[i].q != ASLEEP && mlist[i].q != HELD &&
          !(onrc (CANGO, rr, atcol) && onrc (CANGO, atrow, cc)))
      { mlist[i].q = ASLEEP; setrc (SLEEPER, rr, cc); }
    }
    dwait (D_BATTLE, "Adjacent, but no direction known!");
    return (0);
  }

  /* Blows that do no harm: something better, else away (see futileblows) */
  if (futileblows (mdir)) return (1);

  /* If we could die this round, tell the user about it */
  if (danger >= Hp) display ("In trouble...");
  
  /* Well, nothing better than to hit the beast! Tell dwait about it */
  dwait (D_BATTLE, "Attacking %s(%d) direction %d (total danger %d)...", 
         monster, mbad, mdir, danger);

  /* Record the monster type */
  lastmonster = monc-'A'+1;

  /* Move towards the monster (this causes us to hit him) */
  rmove (1, mdir, T_FIGHTING);    
  lyinginwait = 0;
  foughtmonster = DIDFIGHT;
  return (1);
}

/*
 * tomonster: if we can see a monster (and either it is awake or we
 * think we can beat it) then pick the worst one, call battlestations,
 * and then call gotowards to move toward the monster. If the monster
 * is an odd number of turns away, sit once to assure initiative before
 * charging after him. Special case for sitting on a door.
 */

int   tomonster ()
{ register int i, dist, rr, cc, mdir = NONE, mbad = NONE;
  int   closest, which, danger = 0, adj = 0;
  char  monc = ':', monchar = ':', *monster;
  static int tolevel = NONE, torow = NONE, tocol = NONE;
  int   target = NONE;

  /* If no monsters, fail */
  if (mlistlen==0)
    return (0);

  /* 
   * Loop through the monsters, 'which' and 'closest' record the index 
   * and distance of the closest monster worth fighting.
   */
    
  for (i = 0, which = NONE, closest = 999; i < mlistlen; i++)
  { dist = max (abs (mlist[i].mrow - atrow), abs (mlist[i].mcol - atcol));
    monchar = mlist[i].chr;

    /* Never go looking for PC Rogue's slime: every miss makes another */
    if (version == RV55A && monchar == 'S') continue;

    /* Climbing out with the Amulet, wake no one: fight only those who come */
    if (climbing () && mlist[i].q != AWAKE) continue;

    /* Handle teleporter scroll after hold monster scroll, */
    /* the monster is still shown on the screen at the old location. */
    /* Do not consider this monster after teleport. */
    { int atroom = whichroom (atrow, atcol);
      int mroom = whichroom (mlist[i].mrow, mlist[i].mcol);
      if (atroom != NONE && mroom != NONE && atroom != mroom &&
	  (version < RV53A || mlist[i].q == HELD) && dist > 2)
	continue;
    }

    /* 
     * IF   we are not using a magic arrow OR
     *      we want to wake this monster up AND we can beat him OR
     *      he is standing near something we want and we will have to 
     *        fight him anywhay
     * THEN consider fighting the monster.
     *
     * Don't pick fights with sleepers if cosmic.  DR UTexas 25 Jan 84 
     */
    
    if (usingarrow || mlist[i].q == AWAKE || 
        (!cosmic && wanttowake (monchar) &&
	 (avghit (i) <= 50 || (maxhit (i) + 50 - k_wake) < Hp)) ||
	(mlist[i].q == HELD && Hp >= Hpmax))
    { danger += maxhit(i);		/* track total danger */
      adj++;				/* count number of monsters */

      /* Is he the monster we set out for last turn? */
      if (Level == tolevel && mlist[i].mrow == torow && mlist[i].mcol == tocol)
        target = i;

      /* If he is the closest monster, save his index and distance */
      if (dist < closest)
      { closest = dist; which = i; monc = mlist[i].chr; mbad = avghit(i); }

      /* Or if he is meaner than another equally close monster, save him */
      else if (dist == closest && avghit(i) > avghit(which))
      { dwait (D_BATTLE, "Chasing %c(%d) rather than %c(%d) at distance %d.",
               mlist[i].chr, avghit(i), mlist[which].chr,
               avghit(which), dist);

        closest = dist; which = i; monc = mlist[i].chr; mbad = avghit(i);
      }
    }
  }

  /* No monsters worth bothering, return failure */
  if (which < 0) { tolevel = NONE; return (0); }

  /*
   * The closest monster changes as we walk.  To shoot at a sleeping
   * monster we go to a square in line with it, and on the way another
   * sleeper can become the closest; the square in line with that one
   * may lie back where we came from: an endless loop.  So we stay with
   * the monster we set out for while it is there, unless the closest
   * one is awake and has to be dealt with first.
   */
  if (target != NONE && target != which && mlist[which].q == ASLEEP)
  { which = target; monc = mlist[which].chr; mbad = avghit (which);
    closest = max (abs (mlist[which].mrow - atrow),
                   abs (mlist[which].mcol - atcol));
  }
  tolevel = Level; torow = mlist[which].mrow; tocol = mlist[which].mcol;

  /* Save the monsters location in registers */
  rr = mlist[which].mrow - atrow; cc = mlist[which].mcol - atcol;

  /* If the monster is on an exact diagonal, record direction */
  mdir = (rr==0 || cc==0 || abs(rr)==abs(cc)) ? direc (rr, cc) : -1;

  /* Get a string which names the monster */
  monster = monname (monc);

  /* If 'battlestations' has an action, use that action */
  if (battlestations (which, monster, mbad, danger, mdir, closest, 1, adj))
    return (1);

  /* If he is an odd number of squares away, lie in wait for him */
  if ((closest&1) == 0 && !lyinginwait)
  { command (T_FIGHTING, "s");
    dwait (D_BATTLE, "Waiting for monster an odd number of squares away...");
    lyinginwait = 1;
    return (1);
  }

  /* "We have him! Move toward him!" */
  if (gotowards (mlist[which].mrow, mlist[which].mcol, 0))
  { goalr = mlist[which].mrow; goalc = mlist[which].mcol;
    lyinginwait = 0;
    return (1);
  }

  /* Could not find a path to the monster, record failure */
  return (0);
}

/*
 * wanttowake is true for monsters without special attacks, such that the
 * expected damage from hits is a reasonable estimate of their vorpalness.
 * Some monsters are included here because we want to shoot arrows at them.
 */

wanttowake(c) 
char c;
{ char *monster = monname (c);

  if (missedstairs) 
    return (1);

  /*
   * If monster sleeping but won't wake up when we move around him,
   * return wanttowake as false.   DR UTexas 09 Jan 84
   */

  if (streq (monster, "centaur") ||
      streq (monster, "dragon") ||
      streq (monster, "floating eye") ||
      streq (monster, "ice monster") ||
      streq (monster, "leprechaun") ||
      streq (monster, "nymph") ||
      streq (monster, "wraith") ||
      streq (monster, "jabberwock") ||
      streq (monster, "xeroc") ||
      streq (monster, "yeti") ||
      streq (monster, "purple worm") )
    return (0);

  return (1);
}

/*
 * aftermelee:	called when we have just fought a monster, assures
 *		that it wasn't just a confused monster that backed
 *		away and might get a hit on us if we move. Now only
 *		used when we lost a monster from view.
 *
 *		Also rest if we are critically weak and have some food.
 */

aftermelee ()
{ 
  /* Climbing out with the Amulet, wait for no one */
  if (foughtmonster > 0 && !climbing ())
  { lyinginwait = 1;  
    command (T_RESTING, "s");
    dwait (D_BATTLE, "Aftermelee: waiting for %d rounds.", foughtmonster);
    return (1);
  }

  /* If critically weak, rest up so traps won't kill us.  DR Utexas */
  if (Hp < 6 && larder > 0)
  { command (T_RESTING, "s");
    display ("Recovering from severe beating...");
    return (1);
  }

  return (foughtmonster = 0);
}

/*
 * battlestations:
 *
 *      We are going into battle. Can we think of anything better to
 *      to than simply hacking at him with our weapon?
 */

/*
 * Fight and level notes, for study: with RGMFIGHT set, and gathered by
 * rgmloop into fights.csv and levels.csv (from the strategy experiments
 * of November 2026).  fightnote keeps how we stood when the present
 * fight began and how we stand now, written to "fight.dbg" as we exit,
 * so that the fights we die in can be looked at; a fight is a run of
 * calls with no gap of 8 turns.  levelnote keeps the turn, experience,
 * hit points, armour and what we left behind as we first reach each
 * level, written to "levels.dbg".
 */

extern char *getenv ();
static char fnfirst[160], fnlast[160];
static char lnbuf[2400];
static char lnleft[80] = "-:-:-::";

static char fnprev[160];
static void fnallwrite ()
{ FILE *f = fopen ("fightall.dbg", "a");
  if (f != NULL) { fprintf (f, "%s,%s\n", fnfirst, fnprev); fclose (f); }
}

static void fnwrite ()
{ FILE *f = fopen ("fight.dbg", "w");
  if (f != NULL) { fprintf (f, "%s,%s\n", fnfirst, fnlast); fclose (f); }
}

int faintcount = 0;		/* "You faint" seen this game (mess.c) */
static void lnwrite ()
{ FILE *f = fopen ("levels.dbg", "w");
  extern int larder;
  /* (and a last entry as the game ends: E:turn:food:faints so far) */
  if (f != NULL)
  { fprintf (f, "%sE:%d:%d:%d\n", lnbuf, turns, larder, faintcount); fclose (f); }
}

static int fncount (otype, name)
int otype; char *name;
{ register int i, n = 0;
  for (i=0; i<invcount; ++i)
    if (inven[i].count && inven[i].type == otype &&
        (*name == 0 || streq (inven[i].str, name)))
      n += inven[i].count;
  return (n);
}

/* levelnote: on reaching a level (from terpbot) */
void levelnote ()
{ static int enabled = -1, deepest = 0;
  int n = strlen (lnbuf);

  if (enabled < 0)
  { enabled = (getenv ("RGMFIGHT") != NULL);
    if (enabled) atexit (lnwrite);
  }
  if (!enabled || Level <= deepest || n > 2300) return;
  deepest = Level;
  /* (the food we carry on arrival and the faints so far, at the end:
     a level's faints are the next entry's count less its own) */
  { extern int larder;
    snprintf (lnbuf + n, sizeof (lnbuf) - n, "%d:%d:%d:%d:%d:%d:%s:%d:%d ",
              Level, turns, Explev, Exp, Hpmax, Ac, lnleft, larder, faintcount);
  }
  strcpy (lnleft, "-:-:-::");
}

/* leavenote: as we take the stairs, what we know of and leave behind */
void leavenote ()
{ register int i;
  char *e;
  extern int levelmap[];
  int rooms = 0;

  for (i = 0; i < 9; i++) if (levelmap[i] & 02) rooms++;	/* HASROOM */
  sprintf (lnleft, "%d:%d:%d:", slistlen, mlistlen, rooms);
  e = lnleft + strlen (lnleft);
  for (i = 0; i < mlistlen && i < 8; i++)
  { *e++ = mlist[i].chr; *e++ = '0' + mlist[i].q; }
  *e++ = ':';
  for (i = 0; i < slistlen && i < 12; i++)
    *e++ = 'a' + (int) slist[i].what;
  *e = 0;
}

static void fightnote (monster, danger, mdist, adj)
char *monster; int danger, mdist, adj;
{ static int enabled = -1, lastturn = -100;

  if (enabled < 0)
  { enabled = (getenv ("RGMFIGHT") != NULL);
    if (enabled) atexit (fnwrite);
  }
  if (!enabled) return;
  snprintf (fnlast, sizeof (fnlast),
           "%.12s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.20s",
           monster, Level, turns, Hp, Hpmax, Explev, Ac, danger, mdist, adj,
           fncount (potion, "healing") + fncount (potion, "extra healing"),
           fncount (rscroll, "teleportation"),
           fncount (rscroll, "scare monster"),
           havewand ("") != NONE, unknown (potion) != NONE,
           unknown (rscroll) != NONE, unknown (wand) != NONE, ammo,
           stairrow != NONE, on (STAIRS) != 0,
           havewand ("") != NONE ? inven[havewand ("")].str : "");
  /* (RGMFIGHTALL: every fight, not only the last, one line each as the
     next begins (and at exit): its start and its end, as fight.dbg's) */
  if (turns - lastturn > 8)
  { static int all = -1;
    if (all < 0) { all = (getenv ("RGMFIGHTALL") != NULL); if (all) atexit (fnallwrite); }
    if (all && *fnfirst) fnallwrite ();
    strcpy (fnfirst, fnlast);
  }
  strcpy (fnprev, fnlast);
  lastturn = turns;
}

# define die_in(n)	(Hp/n < danger*50/(100-k_run))
# define live_for(n)	(! die_in(n))

battlestations (m, monster, mbad, danger, mdir, mdist, alert, adj)
int m;			/* Monster index */
char *monster;          /* What is it? */
int mbad;               /* How bad is it? */
int danger;             /* How many points damage per round? */
int mdir;               /* Which direction (clear line of sight)? */
int mdist;              /* How many turns until battle? */
int alert;              /* Is he known to be awake? */
int adj;		/* How many attackers are there? */
{ int obj, turns;
  static int stepback = 0;
  static int scaremcount = 0;

  fightnote (monster, danger, mdist, adj);	/* RGMFIGHT, for study */

  /* Ascertain whether we have a clear path to this monster */
  if (mdir != NONE && !checkcango (mdir, mdist))
    mdir = NONE;

  /*
   * An eye next to us that is awake (or an ice monster, isfreezer):
   * nothing is better than killing it, but a wand that does it more
   * surely than a blow, or takes its touch away.  Early on a blow fails
   * about half the time, and a hold that follows is mostly for good.
   */
  if (mbad == EYEFIRST && mdir != NONE)
  { if (!cancelled && (obj = havewand ("cancellation")) != NONE &&
        (cancelled = 10))
      return (point (obj, mdir));

    if ((obj = havewand ("fire")) != NONE ||
        (obj = havewand ("cold")) != NONE ||
        (obj = havewand ("lightning")) != NONE)
      return (point (obj, mdir));

    return (0);
  }

  /* Number of turns is one less than distance (modified if we are hasted) */
  turns = hasted ? (mdist-1)*2 : (mdist-1);

  /* No point in wasting resources when we are invulnerable */
  /* Don't rest when the monster is asleep, as we would wait forever. */
  /* Don't rest when we are arching, as we would wait forever, */
  /* as archmonster marks it as awake although it is really asleep. */
  if (on (SCAREM) && (turns > 0 || confused) &&
      (m == NONE || mlist[m].q != ASLEEP) &&
      (targetmonster == 0 || turns < 2) && !streq(monster, "dragon") &&
      (Hp < percent (Hpmax, 95)) &&
      (scaremcount < 250))
  { scaremcount++;
    command (T_RESTING, "s");
    display ("Resting on scare monster");
    dwait (D_BATTLE, "Battlestations: resting, on scaremonster.");
    return (1);
  }

  scaremcount = 0;  /* Prevent waiting on SCAREM forever */

  /* 
   * Take invisible stalkers into account into account,
   * fightmonster() and tomonster() cant see stalkers.
   */

  if (beingstalked > INVPRES) { turns = 0; danger += INVDAM; }

  /* Debugging breakpoint */
  dwait (D_BATTLE,
        "Battlestations: %s(%d), total danger %d, dir %d, %d turns, %d adj.", 
        monster, mbad, danger, mdir, turns, adj);

  /* 
   * Switch back to our mace or sword?
   */

  if (live_for (1) && turns < 2 && wielding (thrower) && handleweapon ())  
  { dwait (D_BATTLE, "Switching to sword [2]"); return (1); }

  /* 
   * Dont waste magic when on a scare monster scroll
   */
  
  if (on (SCAREM) && !streq (monster, "dragon") &&
      (targetmonster == 0 || turns < 2))
  { dwait (D_BATTLE, "Battlestations: hitting from scaremonster.");
    return (0);
  }

  /* 
   * If we were busy resting on the stairs and we see a monster, go down
   * Go on down if about to be attacked by a monster with an effective
   * magic attack.  DR UTexas 25 Jan 84
   */

  if (on(STAIRS) && ((Level>18 && Level<26) || exploredlevel) && !floating &&
      (die_in(5) ||
       ((seeawakemonster ("rattlesnake") || seeawakemonster ("giant ant")) &&
         (havenamed (ring, "sustain strength") == NONE)) ||
       ((seeawakemonster ("aquator") || seeawakemonster ("rust monster")) &&
        turns < 2 && willrust (currentarmor) &&
	wearing ("maintain armor") == NONE) ||
       seeawakemonster ("medusa") || seeawakemonster ("umber hulk")))
  { if (goupstairs (RUNNING) || godownstairs (RUNNING))
      return (1);
  }

  /* 
   * Are healing potions worthwhile?  If we will die next round and are
   * missing real HP, drink now - INCLUDING when the monster is already
   * adjacent (turns==0).  That is the most lethal case, yet the old
   * "turns > 0" guard skipped it.  Healing potions also raise Hpmax, so
   * they are rarely wasted.
   */
   
  if (die_in (1) && Hpmax-Hp > 10 &&
      ((obj = havenamed (potion, "extra healing")) != NONE ||
       (obj = havenamed (potion, "healing")) != NONE))
    return (quaff (obj));
  
  /* 
   * Run away if we are sure of the direction and we are in trouble
   * Dont try to run if a fungi has ahold of us. If we are confused,
   * we will try other things, and we will decide to run later.
   * If we are on a door, wait until the monster is on us (that way
   * we can shoot arrows at him, if we want to).
   * Don't run away from Dragons!!!  They'll just flame you.
   */
   
  if (!confused && !beingheld && (!on(DOOR) || turns < 1) &&
      (!streq (monster, "dragon") || cosmic) && Hp+Explev < Hpmax &&
      ((die_in(1) || Hp <= danger + between (Level-10, 0, 10)) || chicken) &&
      runaway ())
  { display ("Run away! Run away!"); 
    darkdir = NONE; darkturns = 0;
    return(1); } 

  /* 
   * Be clever when facing multiple monsters?
   */
   
  if (adj > 1 && !confused && !beingheld && !on (STAIRS | DOOR) &&
      backtodoor (turns))
    return (1);

  /* PC Rogue's slime divides onto the squares round us: meet it in a door */
  if (version == RV55A && streq (monster, "slime") && !confused &&
      !beingheld && !on (STAIRS | DOOR) && backtodoor (turns))
    return (1);

  /* 
   * stepback to see if he is awake.
   */
   
  if (!alert && !beingheld && !stepback && mdir != NONE &&
      turns == 0 && !on (DOOR | STAIRS))
  { int rdir = (mdir+4)%8;
    if (onrc (CANGO | TRAP, atdrow(rdir), atdcol(rdir)) == CANGO)
    { move1 (rdir); stepback = 7; return (1); }
  }
  
  if (stepback) stepback--;     /* Decrement turns until step back again */
  
  /*
   * Should we put on our ring of maintain armor?   DR UTexas 19 Jan 84
   */

  if (live_for (1) && currentarmor != NONE &&
      (leftring == NONE || rightring == NONE) &&
      (seemonster ("aquator") || seemonster ("rust monster")) &&
      willrust (currentarmor) &&
      wearing ("maintain armor") == NONE &&
      (obj = havenamed (ring, "maintain armor")) != NONE &&
      puton (obj))
    return (1);

  if (turns > 1 && live_for (2) && leftring != NONE && rightring != NONE &&
      (seemonster ("aquator") || seemonster ("rust monster")) &&
      wearing ("maintain armor")  == NONE &&
      findring ("maintain armor"))
    return (1);

  /*
   * Should we put on our ring of sustain strength?  DR UTexas 19 Jan 84
   */

  if ((live_for (1) || turns > 0) &&
      (leftring == NONE || rightring == NONE) &&
      (seemonster ("giant ant") || seemonster ("rattlesnake")) &&
      wearing ("sustain strength") == NONE &&
      (obj = havenamed (ring, "sustain strength")) != NONE &&
      puton (obj))
    return (1);

  if ((live_for (2) || turns > 1) &&
      leftring != NONE && rightring != NONE &&
      (seemonster ("giant ant") || seemonster ("rattlesnake")) &&
      wearing ("sustain strength")  == NONE &&
      findring ("sustain strength"))
    return (1);

  /* 
   * Should we put on our ring of regeneration? Make sure we wont kill
   * ourselves trying to do it, by checking how many turns it will take to
   * get it on compared to the number of hits we can take.
   */
  
  /* Have a ring and a free hand, one turn */
  if (Hp < Hpmax && die_in (4) && (live_for (1) || turns > 0) &&
      (leftring == NONE || rightring == NONE) &&
      !(turns == 0 && (streq (monster, "rattlesnake") ||
                       streq (monster, "giant ant"))) &&
      wearing ("regeneration") == NONE &&
      (obj = havenamed (ring, "regeneration")) != NONE &&
      puton (obj))
    return (1);

  /* Have a ring and both hands are full, takes two turns */
  if (Hp < Hpmax && die_in (4) && (live_for (2) || turns > 1) &&
      leftring != NONE && rightring != NONE &&
      wearing ("regeneration") == NONE &&
      findring ("regeneration"))
    return (1);

  /* 
   * Haste ourselves?
   */
   
  if (!hasted && version > RV36A && version != RV55A &&	/* PC: no use */
      (turns > 0 || live_for (1)) &&
      die_in (2) && (obj = havenamed (potion, "haste self")) != NONE &&
      quaff (obj))
    return (1);

  /* 
   * Confuse the poor beast?
   */
   
  if (die_in (2) && turns > 0 && !redhands &&
      ((obj = havenamed (rscroll, "monster confusion")) != NONE))
    return (reads (obj));
  
  /* 
   * Put them all to sleep? This does us little good, since we cant
   * currently infer that we have a scroll of Hold Monster. But we
   * will read scrolls of identify on the second one.  Bug, this
   * does not put them to sleep, it just holds them in place.
   * We have a lot more programming to do here!!!!   Fuzzy
   */
   
  if (die_in (1) && (obj = havenamed (rscroll, "hold monster")) != NONE &&
      reads (obj))
  { holdmonsters ();
    return (1);
  }
   
  /* 
   * Drop a scare monster?
   */
   
  if (die_in (1) && !streq(monster, "dragon") &&
      (obj = havenamed (rscroll, "scare monster")) != NONE &&
      (m == NONE || mlist[m].q != ASLEEP) &&
      (targetmonster == 0 || turns < 2) &&
      drop (obj))
  { set (SCAREM);
    droppedscare++;
    return (1);
  }
  
  /* 
   * Buy buy birdy!  Teleport an adjacent attacker away - and also a dragon
   * even at range: it flames us from a distance and we (rightly) won't
   * flee it, so waiting for it to close just means eating flame first.
   */
   
  if (die_in (1) && mdir != NONE && (turns == 0 || streq (monster, "dragon")) &&
      (obj = havewand ("teleport away")) != NONE &&
      point (obj, mdir))
  { if (streq (monster, "violet fungi")) beingheld = 0;
    if (streq (monster, "venus flytrap")) beingheld = 0;
    return (1);
  }

  /* 
   * Eat dust, turkey!
   */
   
  if (die_in (1) && turns == 0 &&
      (obj = havenamed (rscroll, "teleportation")) != NONE)
  { beingheld = 0;
    return (reads (obj));
  }


  /* 
   * The better part of valor...
   */
   
  if ((die_in (1) && turns == 0 || fainting ()) && quitforhonors ())
    return (1);

  /*
   * If we trust our magic arrow, give it a whirl
   */

  if (!confused && cheat && usingarrow && goodarrow > 10 && turns == 0)
    return (0);

  /* 
   * Try to protect our armor from Rusties.  Asleep or awake: their blows
   * do no harm but the rust, and waiting until one is known to be awake
   * meant walking up to a sleeper in our armor, or meeting one in a dark
   * room and trading a blow first.  Heroes of PC Rogue had their armor
   * rusted in 196 games of 300, five times a game, 21 times in one.
   */

  if (!cursedarmor && currentarmor != NONE &&
      currentarmor == havearmor (1, NOPRINT, ANY) &&	/* not a spare */
      (seemonster ("rust monster") || seemonster ("aquator")) &&
      live_for (1) &&
      !(cosmic && Level < 8) &&               /* DR UTexas 25 Jan 84 */
      willrust (currentarmor) &&
      wearing ("maintain armor") == NONE &&
      takeoff ())
  { return (1); }

  /* 
   * Any life saving wands?
   */
   
  if (die_in (2) && Hp > 40 && turns < 3 &&
      !(streq (monster, "purple worm") || streq (monster, "jabberwock")) &&
      (obj = havewand ("drain life")) != NONE)
    return (point (obj, 0));

  if (mdir != NONE && die_in (2) &&
      (!cosmic || Level > 18) &&          /* DR UTexas 31 Jan 84 */
      (streq (monster, "dragon")     || streq (monster, "purple worm")   || 
       streq (monster, "jabberwock") || streq (monster, "medusa")        ||
       streq (monster, "xorn")       || streq (monster, "violet fungi")  || 
       streq (monster, "griffin")    || streq (monster, "venus flytrap") ||
       streq (monster, "umber hulk") || streq (monster, "black unicorn")) &&
      (obj = havewand ("polymorph")) != NONE)
    return (point (obj, mdir));
  
  /*
   * PC Rogue: a potion thrown at a monster always hits it.  Paralysis
   * holds it until we strike it, confusion and blindness confuse it.
   */
  if (version == RV55A && mdir != NONE && m != NONE && mlist[m].q != HELD &&
      (die_in (2) || (die_in (3) && adj > 1)) &&
      ((obj = havenamed (potion, "paralysis")) != NONE ||
       (obj = havenamed (potion, "confusion")) != NONE ||
       (obj = havenamed (potion, "blindness")) != NONE))
  { int holds = stlmatch (inven[obj].str, "paralysis");
    if (throw (obj, mdir))
    { if (holds) mlist[m].q = HELD;
      display ("Potion thrown");
      return (1);
    }
  }

  /* 
   * Any life prolonging wands?
   */
   
  if ((die_in (1) || (turns == 0 && streq (monster, "floating eye")) ||
      (turns == 0 && version != RV55A && streq (monster, "ice monster"))) &&
      mdir != NONE && mdist < 6 && !on(DOOR) &&
      ((obj = havewand ("fire")) != NONE &&  !streq(monster, "dragon") ||
       (obj = havewand ("cold")) != NONE ||
       (obj = havewand ("lightning")) != NONE))
    return (point (obj, mdir));

  if (die_in (2) && mdir != NONE && !slowed && (turns>0 || live_for (2)) && 
      (obj = havewand ("slow monster")) != NONE &&
      (slowed = 5))
    return (point (obj, mdir));

  /*
   * A medusa's gaze is lost to a wand of cancellation: zap her before it
   * finds us, while she is still some way off.  Once we are confused it
   * has done its work.  (Rogue 5.3 on and PC Rogue: the gaze needs a
   * medusa not cancelled.)
   */
  if (mdir != NONE && !cancelled && !confused && streq (monster, "medusa") &&
      (m == NONE || mlist[m].q != ASLEEP) &&
      (obj = havewand ("cancellation")) != NONE &&
      (cancelled = 10))
    return (point (obj, mdir));

  if (mdir != NONE && !cancelled && turns == 0 &&
      (streq (monster, "wraith") ||
       streq (monster, "vampire") ||
       streq (monster, "floating eye") ||
       version != RV55A && streq (monster, "ice monster") ||
       streq (monster, "leprechaun") ||
       streq (monster, "violet fungi") ||
       streq (monster, "venus flytrap")) &&      
      (obj = havewand ("cancellation")) != NONE &&
      (cancelled = 10))
  { if (streq (monster, "violet fungi") || streq (monster, "venus flytrap"))
      beingheld = 0;
    return (point (obj, mdir));
  }

  if (((die_in (3) && live_for (1)) ||
       (turns == 0 && streq (monster, "floating eye")) ||
       (turns == 0 && version != RV55A && streq (monster, "ice monster"))) &&
      mdir != NONE &&
      (((obj = havewand ("magic missile")) != NONE && turns > 0) ||
       ((obj = havewand ("striking")) != NONE && turns == 0 &&
        obj != currentweapon)))	/* A blow with it does as much */
    return (point (obj, mdir));

  /* 
   * Since we have no directional things, we will try to run even though
   * we are confused. Again, wait at door until the monster is on us.
   * Don't run away from dragons, they'll just flame you!!
   */
   
  if (confused && !beingheld && (!on(DOOR) || turns < 1) &&
      ! streq (monster, "dragon") &&
      ((die_in (1) && Hp+Explev/2+3 < Hpmax) || chicken) && 
      runaway ())
  { display ("Run away! Run away!"); return(1); }
  
  /* 
   * We can live for a while, try to get to a position where we can run
   * away if we really get into trouble.  Dont run away from dragons,
   * they'll just flame you!!!
   *
   * Not from a monster that is asleep: it is we who go to it.  The
   * place to run from can be the stairs, and setting out for the
   * monster again takes us off them, back and forth for ever.
   */

  if (!confused && !beingheld && ! streq (monster, "dragon") &&
      (m == NONE || mlist[m].q != ASLEEP) &&
      (mdir < 0 || turns < 5) &&
      (((adj > 1 || live_for (1)) && die_in (4) && !canrun ())) && !fainting() &&
      unpin ())
  { display ("Unpinning!!!"); return(1); }

  /* 
   * Light up the room if we are in combat.
   */
   
  if (turns > 0 && die_in (3) && lightroom ())
    return (1);

  /* 
   * We arent yet in danger and can shoot at the old monster.
   */
   
  if ((live_for (5) || turns > 1) && shootindark ())
    return (1);

  /* 
   * Try out an unknown wand?  Try shooting unknown wands at 
   * rattlesnakes since they are such a pain.   DR UTexas  19 Jan 84
   */
   
  if (live_for (2) && (Level > 8 || streq (monster, "rattlesnake") ||
                                    streq (monster, "giant ant")) &&
      mdir != NONE && on(ROOM) && mdist < 6 &&
      ((obj = unknown (wand)) != NONE) && point (obj, mdir))
  { usesynch = 0;
    /* zappedunknown = TRUE; */		/* DR UTexas  19 Jan 84 */
    return (1);
  }

  /* 
   * Wait to see if he is really awake.
   */
   
  if (!alert && !lyinginwait && turns > 0)
  { command (T_FIGHTING, "s");
    dwait (D_BATTLE, "Waiting to see if he is awake...");
    lyinginwait = 1;
    return (1);
  }

  /* 
   * Archery: try to move into a better position, and after that, try to
   * shoot an arrow at the beast. Conserve arrows below SAVEARROWS.
   */

  if ((streq (monster, "leprechaun") ||
       streq (monster, "nymph") ||
       streq (monster, "floating eye") ||
       version != RV55A && streq (monster, "ice monster") ||
       streq (monster, "giant ant") ||
       streq (monster, "rattlesnake") ||
       streq (monster, "wraith") ||
       streq (monster, "vampire") ||
       streq (monster, "centaur") ||   /* DR UTexas 21 Jan 84 */
       die_in (1+k_arch/20) || ammo > SAVEARROWS+5-k_arch/10) &&
      (obj = havemissile ()) != NONE)
  {
    /* Move into position */  
    if ((!alert || mdir < 0) && turns > 0 && archmonster (m, 1))
      return (1);

    /* If in position */
    if (!on (HALL) && mdir != NONE && turns > 0)
    { int bow;

      /* Wield the bow if we have time */
      if (!cursedweapon && !wielding (thrower) && turns > 4 &&
          (bow = havebow (1, NOPRINT)) != NONE && wield (bow))
        return (1);

      /* And shoot! */
      throw (obj, mdir);
      return (1);
    }
  }

  /* 
   * Switch back to our mace or sword?
   */

  if (!cursedweapon && wielding (thrower) && handleweapon ())  
  { dwait (D_BATTLE, "Switching to sword [3]"); return (1); }

  /* 
   * No bright ideas. Return and let the caller figure out what to do.
   */
   
  return (0);
}

/*
 * climbing: we hold the Amulet, and every turn on the way out is a turn
 * among the deepest monsters: find the up stairs and go, and little else.
 */

int climbing ()
{ return (have (amulet) != NONE);
}

/*
 * tostuff: if we see something to pick up, go to it. If our pack is full, 
 * try to drop our least useful item. If pack is still full, fail.
 */

int tostuff ()
{ register int i, closest, dist, w, worst, worstval;
  int   which, wrow, wcol;
  stuff what;
  static int tolevel = NONE, torow = NONE, tocol = NONE, tobound = 0;
  int   target = NONE, tdist = 0;

  /* If we don't see anything (or dont care), return failure */
  if (slistlen == 0 || Level == 1 && have (amulet) != NONE) return (0);  

  /* 
   * Now find the closest thing to pick up.  Dont consider things we have
   * already dropped (those squares have the USELESS bit set), unless we
   * have dropped a scroll of SCARE MONSTER, in which case we want our
   * pack to be full.  Dont be fooled by stairs when hallucinating.
   *
   * NOTE: Dont pick up the scaremonster scroll!!!    MLM
   */

  for (i = 0, which = NONE, closest = 99999; i < slistlen; i++)
  { if (!onrc (USELESS, slist[i].srow, slist[i].scol) ||
        (droppedscare && objcount < maxobj &&
         !onrc (SCAREM, slist[i].srow, slist[i].scol)))
    { int deltax = slist[i].scol - atcol;
      int deltay = slist[i].srow - atrow;
      /* Compute real distance to avoid endless loops, max dist is 7000. */
      dist = deltax * deltax + deltay * deltay;

      if (dist == 0)
      { compression = 0;
        continue;
      }

      /* Climbing out with the Amulet, pick up only what is on our way */
      if (climbing () && dist > 9) continue;

      /* Make junk look farther away, but not farther than infinity */
      if (onrc (USELESS, slist[i].srow, slist[i].scol)) dist += 10000;

      /* Remember how far the item we set out for last turn is now */
      if (Level == tolevel && slist[i].srow == torow &&
          slist[i].scol == tocol && dist < 10000)
      { target = i; tdist = dist; }

      /* If this is the closest item, save its distance and index */
      if ((dist + 1) < closest)
      { closest = dist; which = i; }
    }
  }

  /*
   * The distance is measured in a straight line but we walk a path, so
   * a step towards one item can leave a second one looking closer, and
   * the step towards that one brings us back: an endless loop.  So we
   * change our mind only for an item closer than we have yet been to
   * the one we set out for.  That bound shrinks with every change, so
   * the changes must end, yet something that moves or appears close
   * by is still seen, and a target that has gone is simply forgotten.
   */
  if (target != NONE)
  { if (tdist < tobound) tobound = tdist;
    if (closest >= tobound) which = target;
    else tobound = closest;
  }
  else
    tobound = closest;

  /* Could not find anything worth picking up, return failure */
  if (which < 0) return (0);

  /* Found something, save its location and type in registers */
  what= slist[which].what; wrow= slist[which].srow; wcol= slist[which].scol;

  /* We can always pick up more gold; else we need space in our pack */
  if (what == gold && !beingheld || objcount < maxobj)
  { if (gotowards (wrow, wcol, 0))
    { tolevel = Level; torow = wrow; tocol = wcol; return (1); }

    tolevel = NONE;		/* Cannot get there, choose afresh next time */
    return (0);
  }

  /* No space in pack and we cannot drop something here, fail */
  if (on (STUFF | DOOR | TRAP | STAIRS)) return (0);

  /* Must drop something, pick least valuable item to drop */
  for (worst = NONE, worstval = 9999, i = 0;   i < invcount;   i++)
  { if (inven[i].count && !itemis (i, INUSE) && (w = worth (i)) < worstval)
    { worst = i; worstval = w; }

    /* Once we have found a toally useless item, stop looking */
    if (worstval == 0) break; 
  }

  /* Found an item, drop it */
  if (worst != NONE) return (drop (worst));

  /* Pack is full and we cant find something to drop, fail */
  return (0);
}

/*
 * fightinvisible: being hounded by unseen beasties, try something clever.
 */

fightinvisible ()
{ char cmd[20]; register int dir, liberties = 0, lastdir, obj;

  /* Count down the time since we were last hit by a stalker */
  if (--beingstalked < 0)
  { return (beingstalked=0); }

  /* If we are in real trouble, we might want to quit */
  if (beingstalked > INVPRES && Hp < INVDAM && quitforhonors ())
  { return (1); }

  /* Can we teleport out of here? */  
  if (Hp < INVDAM && beingstalked > INVPRES &&
      (obj = havenamed (rscroll, "teleportation")) != NONE && reads (obj))
  { beingstalked = INVPRES-1;
    return (1); }  

  /* Can we quaff a potion of see invisible? */
  if ((obj = havenamed (potion, "see invisible")) != NONE && quaff (obj))
  { beingstalked = 0; return (1); }

  /* If we have some time, try putting on a ring of see invisible */
  if (Hp > (INVDAM * 3/2) && beingstalked > INVLURK &&
      findring ("see invisible"))
  { return (1); }

  /* If we can bail out to the next level, do so */
  if (((beingstalked < INVPRES  && Hp < (INVDAM * 2)) ||
       (beingstalked >= INVPRES && Hp < (INVDAM * 3))) &&
      (goupstairs (RUNNING) || godownstairs (RUNNING)))
  { display ("Running like hell from an invisible stalker...");
    return (1); }

  /* Nothing worth doing, but he is around somewhere */
  if (beingstalked <= INVPRES)
    return (0);

  /* Must fight him 'mano a mano', tell the user (who cant see him either) */
  display ("Fighting invisible stalker...");
  *cmd = '\0';

  /* Record the monster type (for didhit and didmiss, see mess.c) */
  if (version < RV53A)
    lastmonster = ('I'-'A'+1);
  else
    lastmonster = ('P'-'A'+1);

  /* Count how many orthogonal moves we can make */
  for (dir=0; dir<8; dir++)
    if (atdrow(dir) > 0 && atdrow(dir) < 23 &&
        onrc(CANGO, atdrow(dir), atdcol(dir)) &&
        onrc(CANGO, atdrow(dir), atcol) &&
        onrc(CANGO, atrow, atdcol(dir))) 
    { liberties++; lastdir = dir; }

  /* If can only go two ways, then go back and forth (will hit) */
  if (liberties == 1 || liberties == 2)
  { command (T_FIGHTING, "%c%c", keydir[lastdir], keydir[(lastdir+4)&7]);
    return (1);
  }

  /* Try to get away, usually gets to a square with only 2 liberties */
  else if (runaway ()) return (1);

  /* Else run two and then double back on him. If that will */
  /* not work, run in a circle (will hit one out of 4)      */
  for (dir=0; dir<8; dir += 2)
    if ((onrc(CANGO, atdrow(dir), atdcol(dir))) &&
	(onrc(CANGO, atrow+2*deltr[dir], atcol+2*deltc[dir])))
      break;

  if (dir > 7)	command (T_FIGHTING, "hjlk");
  else		command (T_FIGHTING, "%c%c%c", keydir[dir],
			 keydir[dir], keydir[(dir+4)&7]);
  return (1);
}

/*
 * archery: Try to arch sleeping monsters.  The 'mtokill' attr keeps track
 * of how many arrows we want to be able to pump into a monster before we
 * decide to wake him up.  That means we must be that far away AND have
 * that many missiles in our pack.  This number can be modified by our hit
 * and damage bonuses.
 *
 * Note: some monsters are to wimpy archery, and some too mean.     MLM
 */

/* arrows: How many arrows have we? */
static int arrows ()
{ register int i, n = 0;

  for (i = 0; i < invcount; i++)
    if (inven[i].count > 0 && inven[i].type == missile &&
        stlmatch (inven[i].str, "arrow"))
      n += inven[i].count;
  return (n);
}

archery ()
{ register int m, mtk;
  char *monster;

  for (m=0; m < mlistlen; m++)		/* Find a sleeping monster */
  { monster = monname (mlist[m].chr);
    mtk = monatt[mlist[m].chr-'A'].mtokill - gplushit;

    /*
     * An ice monster we wake and fail to kill walks up and freezes us,
     * and in Rogue 5.3 fifty turns frozen is death.  Shoot at one only
     * with a bow and arrows for it, and from far enough away to get off
     * twice the arrows it should take, never from fewer than five squares.
     */
    /*
     * PC Rogue's ice monster is awake, and freezes us with frost from two
     * to six squares off, but bites only for 1d2 beside us: never stand off
     * and shoot at it, close in.
     */
    if (version == RV55A && streq (monster, "ice monster")) continue;

    if (streq (monster, "ice monster"))
    { if (havebow (1, NOPRINT) == NONE || arrows () < 2 * max (mtk, 2))
        continue;
      mtk = max (2 * mtk, 4);
    }

    /*
     * In Rogue 3.4 and 3.6 a sleeping eye never wakes by itself, and one
     * we wound and wake can hold us for ever, as no one starves there:
     * of 100 games that never ended, 39 began with arrows at an eye.
     */
    if (version < RV42A && streq (monster, "floating eye"))
      continue;

    /* Climbing out with the Amulet, shoot only at a nymph: she can steal
     * the Amulet itself in some Rogues */
    if (climbing () && !streq (monster, "nymph"))
      continue;

    /*
     * If he is not awake and either
     *   we are much stronger than he is or
     *   he is a known target for archery and
     * we have enough arrows to wipe this dude out and
     * we have food or he is a leprechaun and we arent hungry yet
     *
     * Then try calling archmonster to move to the right place.
     */
     
    if (mlist[m].q != AWAKE && gplushit != NONE &&
	!(mlist[m].q == HELD && Hp < Hpmax)  &&	/* DR UTexas 26 Jan 84 */
        (maxhit(m) > Hp/3 ||
         streq (monster, "leprechaun")	  ||
         streq (monster, "nymph")	  ||
	 streq (monster, "floating eye")  ||
	 streq (monster, "giant ant")	  ||
	 streq (monster, "rattlesnake")	  ||
	 streq (monster, "centaur")	  ||
	 streq (monster, "ice monster"))  &&
        ammo >= mtk &&
        larder > 0 ||
        ((streq (monster, "leprechaun") && !hungry ()) ||
          streq (monster, "nymph")))
    { dwait (D_BATTLE, "Arching at %c at (%d,%d)",
	     mlist[m].chr, mlist[m].mrow, mlist[m].mcol);
      if (archmonster (m, mtk)) return (1);
      dwait (D_BATTLE, "Archmonster failed in archery.");
    }
  }
  
  return (0);
}

/*
 * pickupafter: Go stand on square where the monster used to be.
 *              If (s)he left something behind (evens just arrows
 *		that missed) we will find it and pick it up.
 *
 * Bug:		Sometimes goes the long way around and doesnt see things.
 */

pickupafter ()
{ /* If no goal */
  if (agoalr < 0 || agoalc < 0)
    return (0);

  /*
   * A monster can die on a trap, but that is no place to go and look
   * for what it dropped: a teleport trap sends us off each time we
   * get there, and we would come back for ever.
   */
  if (onrc (TRAP, agoalr, agoalc))
  { agoalr = agoalc = NONE;
    return (0);
  }

  /* If on goal */  
  if (atrow == agoalr && atcol == agoalc)
  { agoalr = agoalc = NONE;
    return (0);
  }
  
  /* Else go for it */  
  return (gotowards (agoalr, agoalc, 0));
}

/*
 * dropjunk: This doesnt just drop something.  It destroys it.
 *           When an object is thrown diagonally into a corner,
 *           Rogue cant find a place to put it, and the object is
 *           removed from the game.  Used to get rid of empty wands
 *           and staves.  This way, we dont pick them up later,
 *           and mistake them for fresh wands.
 */

dropjunk ()
{ int obj;

  if ((obj = haveuseless ()) != NONE && gotocorner ())
    return (1);

  /*
   * In a corridor or a maze, drop it where we stand: thrown, it comes down
   * on the way on or out (from a dead end, the only square beside us), and
   * we pick it up again as we go.  Left here, it stays behind.
   */
  if (obj != NONE && on (HALL) && drop (obj))
    return (1);

  /*
   * No corner to drop it in: throw it away.  Where it comes down is
   * marked as junk's place, as a corner we drop it in is, or we go and
   * pick it up again, and throw it again, for ever.
   */
  if (obj != NONE)
  { static char look[] = { 0, ':', '!', '?', '/', '=', ')', ')', ')', ']', ',' };
    int t = inven[obj].type;
    /* Set before the throw: its answer may be read before throw returns */
    threwjunk = (t >= 0 && t < (int) sizeof (look)) ? look[t] : 0;
    if (throw (obj, 7)) return (1);
    threwjunk = 0;
  }

  return (0);
}

/*
 * quitforhonors: We are in mortal danger.  Do we want to quit?
 *
 * Strategy:	'quitat' is the score to beat (set in setup);
 *		If we will beat it anyway, dont quit.  If we
 *		wont beat it anyway, dont quit.  If we will just
 *		beat the score by quiting, then do so.
 *
 * Assumes a 10 percent death tax.
 */

quitforhonors ()
{
  if (Gold > quitat && (Gold-Gold/10) <= quitat)
  { quitrogue ("quit (scoreboard)", Gold, 0);
    return (1);
  }

  return (0);
}

/*
 * Getting stuck.  Rules that each want something else can walk us back
 * and forth over a few squares for good: a dark room hides a monster we
 * went off to shoot, and once forgotten we walk back to it; a monster
 * asleep by the only way on gets a wide berth, and so does the way on.
 * Rogue 3.4 and 3.6 end no game by hunger, and such a game went on till
 * our limit of turns (seeds 783801, 809579, 842229).
 *
 * stucknote, called with every command, keeps where we were and what
 * we knew.  We are stuck when of the last STUCKWIN commands at least
 * half were steps, all on STUCKSQ squares or fewer, and nothing changed:
 * nothing new found, no gold, experience, pack or level.  Then we make
 * for the stairs, or else for a sleeping monster (one may lie on the
 * stairs), until one of those changes.
 */

# define STUCKWIN	(400)
# define STUCKSQ	(6)

static short stkr[STUCKWIN], stkc[STUCKWIN];
static char  stkm[STUCKWIN];
static long  stks[STUCKWIN];
static long  stkn = 0;
static long  stucklatch = 0;
int          stuckwide = 0;	/* Stuck: give monsters no wide berth */
int          stuckeyes = 0;	/* Stuck long: a sleeping eye may be hit */
static long  widesince = 0;	/* stkn when stuckwide began */
static long  latchedat = 0;	/* stkn when we found we were stuck */

/* What we hold and where we stand in the game, without what we found */
static long stuckhold ()
{ return ((((long) Level * 7919 + Explev) * 7919 + Exp) * 7919 + Gold) * 131
         + invcount;
}

stucknote ()
{ extern int newfound;
  int k = stkn++ % STUCKWIN;

  stkr[k] = atrow; stkc[k] = atcol;
  stkm[k] = (movedir != NOTAMOVE);
  stks[k] = stuckhold () * 7919 + newfound;
}

static int stuck ()
{ register int i, j, n = 0, moves = 0;
  int sqr[STUCKSQ], sqc[STUCKSQ];
  long sig;

  if (stkn < STUCKWIN) return (0);

  sig = stks[(stkn - 1) % STUCKWIN];
  for (i = 0; i < STUCKWIN; i++)
  { if (stks[i] != sig) return (0);
    moves += stkm[i];
    for (j = 0; j < n; j++)
      if (sqr[j] == stkr[i] && sqc[j] == stkc[i]) break;
    if (j == n)
    { if (n == STUCKSQ) return (0);
      sqr[n] = stkr[i]; sqc[n] = stkc[i]; n++;
    }
  }

  return (moves >= STUCKWIN / 2);
}

unstick ()
{ int genericinit (), sleepvalue ();

  if (stucklatch == 0)
  { if (!stuck ()) return (0);
    stucklatch = stuckhold ();
    latchedat = stkn;
    stucknotefile ();
  }

  /* Something has changed: back to our usual ways */
  if (stuckhold () != stucklatch)
  { stucklatch = 0; stuckwide = stuckeyes = 0; return (0); }

  /*
   * Hungry, with food: dinnertime, which comes after us, first.  Making
   * back and forth for a sleeper behind a sleeping eye, a hero of Rogue
   * 3.6 with three rations fainted for 80,000 commands (seed 818011).
   */
  if (mealdue ())
    return (0);

  display ("Stuck, leaving...");

  /* The stairs, or a sleeper on them, for a while: then on, below */
  if (stkn - latchedat <= STUCKWIN)
  { new_stairs = 1;
    if (godownstairs (RUNNING))
      return (1);

    if (makemove (ATTACKSLEEP, genericinit, sleepvalue, REUSE))
      return (1);
  }

  /*
   * Nowhere to make for: go on as usual, but through the wide berth we
   * give monsters (avoidmonsters), until something changes.  Three
   * sleepers just inside the door to the only way on held a hero of
   * Rogue 3.6 back and forth for 50,000 commands (seed 807733).
   */
  if (!stuckwide) widesince = stkn;
  stuckwide = 1;

  /*
   * Still stuck after that: then a sleeping eye is what holds us, in
   * the only door on, as in seed 808581 of Rogue 3.6.  Struck, it may
   * hold us for good, but mostly one blow kills it; staying is sure.
   */
  if (stkn - widesince > STUCKWIN && !stuckeyes)
  { stuckeyes = 1;
    if (makemove (ATTACKSLEEP, genericinit, sleepvalue, REEVAL))
      return (1);
  }
  else if (stuckeyes && makemove (ATTACKSLEEP, genericinit, sleepvalue, REUSE))
    return (1);

  return (0);
}

/* stucknotefile: with RGMSTUCK naming a file, note each time we are stuck */
stucknotefile ()
{ char *p; FILE *fp; int i;

  if ((p = getenv ("RGMSTUCK")) == NULL || (fp = fopen (p, "a")) == NULL)
    return;
  fprintf (fp, "stuck level %d at %d,%d turns %d gold %d exp %d squares:",
           Level, atrow, atcol, turns, Gold, Exp);
  for (i = 0; i < STUCKWIN; i += 50) fprintf (fp, " %d,%d", stkr[i], stkc[i]);
  fprintf (fp, "\n");
  fclose (fp);
}
