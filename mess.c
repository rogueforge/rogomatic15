/*
 * mess.c: Rog-O-Matic XIV (CMU) Tue Mar 19 21:31:30 1985 - mlm
 * Copyright (C) 1985 by A. Appel, G. Jacobson, L. Hamey, and M. Mauldin
 *
 * mess.c: This file contains all of the functions which parse the 
 * message line.
 */

# include <curses.h>
# include <ctype.h>
# include <string.h>
# include "types.h"
# include "globals.h"

/* Matching macros */
# define MATCH(p) smatch(mess,p,result)

/* Local data recording statistics */
static int monkilled[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static int totalkilled=0, timeshit=0, timesmissed=0, hits=0, misses=0;
static int sumgold=0, sumsqgold=0, numgold=0;

static mhit=0, mmiss=0, mtarget= NONE;

/* Other local data */
identifying = 0;		/* Next message is from identify scroll */
static int fainted = 0;		/* A potion of haste has ended our haste */
static char idname[100];	/* What the thing identified went by */
static stuff idtype = none;	/* and what kind of thing it was */
static int justreadid = 0;	/* True if just read identify scroll */
static char idpending = 0;	/* Letter of the thing we chose to identify */
static int gushed = 0;		/* True ==> water on the head msg recently */
static int echoit;		/* True ==> echo this message to the user */

/* Results from star matcher */
/* Each must hold a whole message, a '*' can match all of it */
static char res1[128], res2[128], res3[128], res4[128];
static char *result[] = { res1, res2, res3, res4 };

/*
 * terpmes: called when a message from Rogue is on the top line, 
 * this function parses the message and notes the information.
 * Note that the messages are all lower cased, to help with 
 * compatability bewtween 3.6 and 5.2, since 5.2 capitalizes more
 * messages than does 3.6.  Trailing punctuation is also ignored.
 * 
 * As of Rogue 5.3, multiple messages are broken into single
 * messages before being passed to parsemsg.  Periods separate
 * multiple messages.
 */

terpmes ()
{ char mess[128];
  register char *m, *mend, *s = screen[0], *t;

  /* PC Rogue shows a repeat count at column 75 (and nothing else there) */
  if (version == RV55A)
  { for (t = s; t < s + 75 && *t == ' '; t++) ;
    if (t == s + 75) return;
  }

  /*
   * So for PC Rogue the message ends at column 74, before the count, or
   * before a " More " or " Cont " that is still on the line.
   */
  t = s + 79;
  if (version == RV55A)
  { t = s + 74;
    for (m = s; m + 6 <= s + 80; m++)
      if (strncmp (m, " More ", 6) == 0 || strncmp (m, " Cont ", 6) == 0)
      { t = m; break; }
  }

  /* Set 't' to the tail of the message, skip backward over blank & dot */  
  for (; t>=s && (*t==' ' || *t=='.'); t--) ; /* Find last non-blank */
  t++;						/* t -> beyond string */
  
  /* 
   * Loop through each message, finding the beginning and end, and 
   * copying it to mess, lower-casing it as we go. Then call parsemsg.
   */
 
  while (s<t)				      /* While more chars in msg */
  { while (*s==' ' && s<t) s++;			/* Skip leading blanks */
    for (m = mess;				/* Copy text */
	 s<t && (version < RV53A || *s != '.' || s[1] != ' ');
	 s++)	
      *m++ = isupper (*s) ? tolower (*s) : *s;	  /* Lower case the char */
    s++;					/* Skip the period, if any */
    *(mend = m) = '\0';				/* Add trailing null */
    if (mess != mend) parsemsg (mess, mend);	/* Parse it */
  }
}

/*
 * pcwords: PC Rogue says some things in other words than the Rogues
 * the rules in parsemsg were written for.  Give back the message in the
 * words of Rogue 5.3 (in a buffer of our own), or the message itself.
 */

static char *pcsays[][2] = {
  { "you are frozen by a blast of frost", "you are frozen" },	/* I */
  { "the frost whizzes by you", "the ice monster misses" },	/* I */
  { "you feel stronger", "you feel stronger, now" },		/* potions */
  { "you feel warm all over", "hey, this tastes great" },
  { "you feel very sick", "you feel very sick now" },
  { "you have a strange feeling", "you begin to sense the presence of monsters" },
  { "you have a strange feeling for a moment",
    "you sense the presence of magic on this level" },
  { "your armor glows faintly", "your armor glows silver for a moment" },
  { "somebody is watching over you",				/* scrolls */
    "you feel as if somebody is watching over you" },
  { "you hear a humming noise", "you hear a high pitched humming noise" },
  { "you hear a growling noise close by", "your nose tingles" },
  { "there is nothing on it to read", "nothing to read" },
  { "it hit you", "it hit" },				/* the hero blind */
  { "it misses you", "it misses" },
  { "a mist envelops you and you fall asleep",			/* traps */
    "a strange white mist envelops you and you fall asleep" },
  { "a dart just hit you in the shoulder",
    "a small dart just hit you in the shoulder" },
  { "a dart whizzes by your ear and vanishes",
    "a small dart whizzes by your ear and vanishes" },
  { "the room is lit by a shimmering blue light", "the room is lit" },
  { "the missle vanishes with a puff of smoke", "missle vanishes" },
  { "that's already in use", "in use" },			/* refusals */
  { "you can't put that on your finger", "not a ring" },
  { "you already have a ring on each hand", "wearing two" },
  { "yuk! why would you want to drink that?", "that's undrinkable" },
  { "ugh, you would get ill if you ate that", "that's inedible!" },
  { "the scroll vanishes", "as you read the scroll, it vanishes" }, /* echo */
  { "you are starting to get hungry", "getting hungry" },
  { "you faint from lack of food", "you faint" },
  { "you feel a bite in your leg", "a bite has weakened you" },	/* R */
  { "a bite momentarily weakens you", "bite has no effect" },
  { "left hand or right hand?", "left or right ring?" },
  { NULL, NULL }
};

/* and some that no Rogue before it said, and we need not hear */
static char *pcquiet[] = {
  "the slime divides", "ick!", "ok, i'll be brief", "and achieve the rank of *",
  "the frost hits the *", "the frost whizzes past the *",	/* I at others */
  "you are damaged by the fall", "you feel bloated and fall asleep", NULL
};

char *pcwords (mess)
char *mess;
{ static char buf[128];
  int i, len = strlen (mess);

  for (i = 0; pcsays[i][0] != NULL; i++)
    if (streq (mess, pcsays[i][0])) break;

  if (pcsays[i][0] != NULL) strcpy (buf, pcsays[i][1]);
  else if (stlmatch (mess, "your armor weakens, oh my!"))	/* aquator */
    strcpy (buf, "your armor weakens");
  else if (stlmatch (mess, "your ") && len > 16 && len < 100 &&
           streq (mess + len - 11, " glows blue"))	/* enchant weapon */
    sprintf (buf, "%s for a moment", mess);
  else if (stlmatch (mess, "you found "))		/* a trap, or gold */
    strcpy (buf, mess + 10);
  else if (stlmatch (mess, "you are now wearing "))	/* armor */
    strcpy (buf, mess + 12);
  else if (stlmatch (mess, "you used to be wearing ") && len < 100)
    sprintf (buf, "was %s", mess + 15);
  else if (stlmatch (mess, "you are hit by the ") && len < 100) /* a bolt */
    sprintf (buf, "the %s hits", mess + 19);
  else
  { for (i = 0; pcquiet[i] != NULL; i++)
      if (smatch (mess, pcquiet[i], result)) return (NULL);
    return (mess);
  }

  return (buf);
}

/* 
 * parsemsg: Parse a single message, and if necessary set variables
 * or call functions.
 */

parsemsg (mess, mend)
register char *mess, *mend;
{ int unknown = 0;
  char idbuf[128];

  echoit = 1;

  /* PC Rogue says some things in other words: use those of Rogue 5.3 */
  if (version == RV55A)
  { if ((mess = pcwords (mess)) == NULL) { echoit = 0; return; }
    mend = mess + strlen (mess);
  }

  /*
   * From Rogue 5.3 on, the thing an identify scroll is read on is named
   * without its letter, "a ring of stealth(garnet)", and we went on
   * calling it by its stone until the pack was looked at again.  We
   * chose the letter ourselves: put it in front, and the answer is taken
   * as Rogue 3.6's "g) a ring of stealth(garnet)" is.  Anything else
   * first, such as "you must identify a potion", is no answer.  Rogue
   * writes the answer after its question, on the same line.
   */
  if (idpending)
  { static char ask[] = "identify what? (* for list): ";
    static char pcask[] = "identify? (* for list): ";	/* PC Rogue, brief */
    char *a = stlmatch (mess, ask) ? mess + sizeof (ask) - 1 :
              stlmatch (mess, pcask) ? mess + sizeof (pcask) - 1 : mess;
    if (version >= RV53A && mend - a < sizeof (idbuf) - 4 &&
        (ISDIGIT (*a) || *a == '+' || *a == '-' ||
         stlmatch (a, "a ") || stlmatch (a, "an ")))
    { sprintf (idbuf, "%c) %s", idpending, a);
      mess = idbuf; mend = idbuf + strlen (idbuf);
      identifying = 1;
    }
    idpending = 0;
  }

  /*----------------Take action based on type of message-------------*/

  /*
   * PC Rogue, brief, asks for an item as "Wield? (* for list): " and says
   * "Range is 'a' to 'e'" of a key that is no letter of the pack.
   */
  if (version == RV55A && MATCH("*? (* for list)*"))
  { echoit = 0;
    if (stlmatch (mess, "wield?")) wieldreply ();
    else if (stlmatch (mess, "drop?")) dropreply ();
  }
  else if (version == RV55A && MATCH("range is *")) echoit = 0;

  else if (MATCH("was wearing *")) ;

  /*
   * From Rogue 4.22 on, what we wield or put on is named with its letter,
   * as a thing picked up is: "wielding a +1,+0 short bow (f)".  Taken for
   * one, it went into our list a second time and every later letter was
   * one out, until the look at the whole pack that wielding asks for.
   * We know already what we wield or put on, from our own command.
   */
  else if (MATCH("wielding *") || MATCH("* hand) (*)") ||
           (version == RV55A &&			/* PC Rogue */
            (MATCH("now wielding *") || MATCH("you are now wielding *"))))
    echoit=0;

  /* Message indicates we picked up a new item */
  else if (mend - mess >= 3 && mend[-1]==')' && mend[-3]=='(')
  { echoit = !inventory (mess, mend); identifying = justreadid = 0; }

  /* Message describes an old item already in our pack */
  else if (mess[1]==')')
  { int wasidentifying = identifying;
    echoit = identifying; identifying = justreadid = 0; inventory(mess,mend);
    if (wasidentifying) namedbyidentify (DIGIT (*mess));
  }

  /* Rogue 5.4's mysterious trap does nothing but say one of these */
  else if (MATCH("a mysterious trap")) nametrap (TRAP,NEAR);

  /* Rogue 5.4, a blind hero searching, said tersely */
  else if (MATCH("a secret door") || MATCH("a secret passage")) ;
  else if (MATCH("you are suddenly in a parallel dimension") ||
           MATCH("the light in here suddenly seems *") ||
           MATCH("you feel a sting in the side of your neck") ||
           MATCH("multi-colored lines swirl around you, then fade") ||
           MATCH("a * light flashes in your eyes") ||
           MATCH("a spike shoots past your ear!") ||
           MATCH("* sparks dance across your armor") ||
           MATCH("you suddenly feel very thirsty") ||
           MATCH("you feel time speed up suddenly") ||
           MATCH("time now seems to be going slower") ||
           MATCH("you pack turns *!"))
    nametrap (TRAP,HERE);

  /* A random message, switch of first char to save some time... */
  else switch (mess[0])
  { case 'a':
      if (MATCH("as you read the scroll, it vanishes")) echoit=0;
      else if (MATCH("a cloak of darkness falls around you"))
      { infer (potion, "blindness"); blinded=1; }
      else if (MATCH("a teleport trap")) nametrap (TELTRAP,NEAR);
      else if (MATCH("a trapdoor")) nametrap (TRAPDOR,NEAR);
      else if (MATCH("an arrow killed you")) ;
      else if (MATCH("an arrow shoots *"))
      { arrowshot=1; nametrap(ARROW,HERE); }
      else if (MATCH("an arrow trap")) nametrap (ARROW,NEAR);
      else if (MATCH("a beartrap")) nametrap (BEARTRP,NEAR);
      else if (MATCH("a strange white mist *")) nametrap (GASTRAP,HERE);
      else if (MATCH("a sleeping gas trap")) nametrap (GASTRAP,NEAR);
      else if (MATCH("a small dart *")) nametrap (DARTRAP,HERE);
      else if (MATCH("a dart trap")) nametrap (DARTRAP,NEAR);
      else if (MATCH("a poisoned dart killed you")) ;
      else if (MATCH("a poison dart trap")) nametrap (DARTRAP,NEAR);
      else if (MATCH("a rust trap")) nametrap (WATERAP,NEAR);
      else if (MATCH("a gush of water hits you on the head")) gushed++;
      else if (MATCH("a sting has weakened you")) ;
      else if (MATCH("a bite has weakened you")) ;
      else if (MATCH("a ring *")) ;
      else if (MATCH("a wand *")) ;
      else if (MATCH("a staff *")) ;
      else if (MATCH("a scroll *")) ;
      else if (MATCH("a potion *")) ;
      else if (MATCH("an apricot")) ;
      else if (MATCH("a +*")) ;
      else if (MATCH("a -*")) ;
      else if (MATCH("an +*")) ;
      else if (MATCH("an -*")) ;
      else unknown++;
      break;

    case 'b':
      if (MATCH("bolt bounces")) infer (wand, "lightning");
      else if (MATCH("bolt hits")) infer (wand, "lightning");
      else if (MATCH("bolt misses")) infer (wand, "lightning");
      else if (MATCH("bummer, this food tastes awful")) ;
      else if (MATCH("bummer!  you've hit the ground")) floating=0;
      else if (MATCH("bite has no effect")) ;
      else unknown++;
      break;

    case 'c': 
      if (MATCH("call it*")) echoit=0;   /* Handled in getrogue() */
      /* Rogue 3.4, of armor we tried to take off */
      else if (MATCH("can't get it off")) curseditem ();
      else unknown++;
      break;

    case 'd':
      if (MATCH("defeated the *")) { echoit=0; killed(res1); }
      else if (MATCH("defeated it")) { echoit=0; killed("it"); }
      else if (MATCH("defeated *")) { echoit=0; killed(res1); }
      else if (MATCH("drop what*")) { echoit=0; dropreply(); }
      else if (MATCH("dropped *")) ;
      else unknown++;
      break;

    case 'e':
      if (MATCH("eat what*")) echoit=0;
      else if (MATCH("everything looks so boring now")) cosmic=0;
      else unknown++;
      break;

    case 'f': 
      if (MATCH("flame *")) ;
      else if (MATCH("far out!  everything is all cosmic again"))
      { blinded=0; cosmic=1; }		/* Still tripping, see "veil" below */
      else unknown++;
      break;

    case 'g':
      if (MATCH("getting hungry"))
      { echoit=0; if (version < RV36A && !hunger34) Ms[0] = hunger34 = 'H'; }
      else if (MATCH("getting the munchies")) echoit=0;
      else unknown++;
      break;

    case 'h':
      if (MATCH("hey, this tastes great*")) infer (potion, "restore strength");
      else if (MATCH("huh? what? who?")) ;
      else if (MATCH("heavy!  that's a nasty critter!")) ;
      else if (MATCH("hello *")) echoit=0;	/* Rogue greets us */
      else unknown++;
      break;

    case 'i':
      if (MATCH("it hit")) { washit ("it"); echoit=0; }
      else if (MATCH("it misses"))  { wasmissed ("it"); echoit=0; }
      else if (MATCH("it appears confused")) ;
      /* Rogue 5.3 on, tersely, a medusa we cannot see */
      else if (MATCH("its gaze has confused you")) confused = 1;
      else if (MATCH("ice *")) ;
      else if (MATCH("identify what*")) echoit=0;
      else if (MATCH("item:*")) echoit=0;
      /*
       * We asked to wield or throw what we already use: look again.  But
       * asked to wield a weapon, it is the one in our hand, as wieldreply
       * noted, whatever our last look at the pack said, and another look
       * may lose it again.  In PC Rogue a sword shown with garbage for the
       * monster it slays left the long sword in hand out of our inventory,
       * each look after the wield lost it again, and we asked to wield it
       * nearly 50,000 times until we gave up (seeds 1024981, 1026550).
       */
      else if (MATCH("in use"))
      { if (functionchar (lastcmd) == 'w' && currentweapon != NONE &&
            (inven[currentweapon].type == hitter ||
             inven[currentweapon].type == thrower ||
             inven[currentweapon].type == missile))
          usesynch = 1;
        else
          usesynch = 0;
      }
      else if (MATCH("illegal command*")) { echoit=0; illcmd=1; }
      else if (MATCH("i see no way*"))
      { unset (STAIRS); findstairs (atrow, atcol); }
      else if (MATCH("it appears to be cursed")) curseditem ();
      else if (MATCH("it make*")) ;
      else unknown++;
      break;

    case 'j':
    case 'k':
      unknown++;
      break;

    case 'l':
      if (MATCH("left or*")) echoit=0;
      /* A ';' was no answer to that: getrogue has said left for us */
      else if (MATCH("l or r")) echoit=0;
      else unknown++;
      break;

    case 'm':
      if (MATCH("missile vanishes")) infer (wand, "magic missile");
      else if (MATCH("missle vanishes")) infer (wand, "magic missile");
      else if (MATCH("my, that was a yummy *")) ;
      else if (MATCH("moved onto *")) set (STUFF);
      else unknown++;
      break;

    case 'n':
      if (MATCH("nothing happens"))
      { if (lastwand >= 0 && lastwand < MAXINV) inven[lastwand].charges = 0; }
      else if (MATCH("no more *")) ;
      else if (MATCH("nothing appropriate")) ;
      else if (MATCH("no room")) ;
      /* We took for a scroll what is none: look at the pack again */
      else if (MATCH("nothing to read")) usesynch = 0;
      /* Nor is what we went to put on a ring */
      else if (MATCH("not a ring")) usesynch = 0;
      /* Nor are we wearing what we went to take off */
      else if (MATCH("no rings")) usesynch = 0;
      else if (MATCH("not wearing *")) usesynch = 0;
      else unknown++;
      break;

    case 'o':
      if (MATCH("oh no! an arrow shot *"))
      { arrowshot=1; nametrap(ARROW,HERE); }
      else if (MATCH("oh, now this scroll has a map *"))
      { infer (rscroll, "magic mapping"); didreadmap = Level; }
      else if (MATCH("oh, bummer!  everything is dark!  help!"))
      { infer (potion, "blindness"); blinded=1; }
      else if (MATCH("oh, wow!  everything seems so cosmic!"))
      { infer (potion, "hallucination"); cosmic=1; }
      else if (MATCH("oh, wow!  you're floating in the air!"))
      { infer (potion, "levitation"); floating=1; }
      else if (MATCH("oh, wow, that tasted good")) ;
      else unknown++;
      break;

    case 'p':
      if (MATCH("please spec*")) echoit=0;
      else if (MATCH("put on what*")) echoit=0;
      else unknown++;
      break;

    case 'q':
      if (MATCH("quaff what*")) echoit=0;
      else unknown++;
      break;

    case 'r':
      if (MATCH("range is 'a' to '*'")) 
      { echoit=0;
        if (*res1-'a'+1 != invcount)
        { dwait (D_INFORM, "Range check failed..."); usesynch = 0; }
      }
      else if (MATCH("read what*")) echoit=0;
      else if (MATCH("rogue version *")) echoit=0;
      else unknown++;
      break;

    case 's':
      if (MATCH("she stole *")) usesynch = 0;
      else if (MATCH("sting has no effect")) ;
      else if (MATCH("some food")) ;
      else unknown++;
      break;

    case 't':
      if (MATCH("throw what*")) echoit=0;
      /* Rogue 5.4: a scare monster scroll dropped while a flytrap holds us */
      else if (MATCH("the * suddenly lets you go")) beingheld = 0;
      /* A bolt we zapped bounces off a wall: it names the wand too, */
      /* from Rogue 4.22 on (Rogue 3.6 says "The bolt bounces" of all) */
      else if (MATCH("the * bounces"))
      { if (zapunknown () && version >= RV42A)
        { if (streq (res1, "bolt")) infer (wand, "lightning");
          else if (streq (res1, "flame") && !seemonster ("dragon"))
            infer (wand, "fire");
          else if (streq (res1, "ice")) infer (wand, "cold");
        }
      }
      /*
       * The bolt of a wand of lightning, fire or cold, when we have just
       * zapped one.  (Rogue knows the wand from then on, and names it in
       * the next inventory, but we went on calling it by its wood.)
       */
      else if (MATCH("the bolt *")) { if (zapunknown ()) infer (wand, "lightning"); }
      /* A dragon's breath is "the flame" too: it names no wand of ours */
      else if (MATCH("the flame *"))
      { if (zapunknown () && !seemonster ("dragon")) infer (wand, "fire"); }
      else if (MATCH("the ice hits")) { if (zapunknown ()) infer (wand, "cold"); }
      else if (MATCH("the ice misses")) { if (zapunknown ()) infer (wand, "cold"); }
      else if (MATCH("the ice hits the *"))
      { if (zapunknown ()) infer (wand, "cold"); echoit=0; mshit (res1); }
      else if (MATCH("the ice misses the *"))
      { if (zapunknown ()) infer (wand, "cold"); echoit=0; msmiss (res1); }
      else if (MATCH("the ice whizzes by you"))
      { if (zapunknown ()) infer (wand, "cold"); else if (!zapping ()) wasmissed ("ice monster"); }
      else if (MATCH("the ice whizzes past *")) { if (zapunknown ()) infer (wand, "cold"); }
      else if (MATCH("the * hits it")) {echoit=0; mshit ("it");}
      else if (MATCH("the * misses it")) {echoit=0; msmiss ("it");}
      else if (MATCH("the * hits the *")) {echoit=0; mshit (res2);}
      else if (MATCH("the * misses the *")) {echoit=0; msmiss (res2);}
      /* PC Rogue, brief: "The kestral hit you", "The emu misses you" */
      else if (version == RV55A && MATCH("the * hit you"))
      { washit (res1); gushed=0; echoit=0; }
      else if (version == RV55A && MATCH("the * misses you"))
      { wasmissed (res1); echoit=0; }
      else if (MATCH("the * hit")) { washit (res1); gushed=0; echoit=0; }
      else if (MATCH("the * misses")) { wasmissed (res1); echoit=0; }
      else if (MATCH("the * appears confused")) ;
      else if (MATCH("the rust vanishes instantly"))
      { if (gushed) { gushed = 0; nametrap (WATERAP, HERE); } }
      /* In Rogue 3.4 and 3.6 a scroll of light says these as well */
      else if (MATCH("the room is lit"))
      { setnewgoal (); infer (*lastcmd == 'r' ? rscroll : wand, "light"); }
      else if (MATCH("the corridor glows*"))
      { infer (*lastcmd == 'r' ? rscroll : wand, "light"); }
      else if (MATCH("the * has confused you")) confused = 1;
      else if (MATCH("this scroll is an * scroll"))
      { infer(rscroll, res1);
        if (stlmatch (res1, "identify")) readident (res1); }
      else if (MATCH("that's not a valid item"))
      { echoit = justreadid < 1; if (justreadid-- == 0) sendnow (" *");
        if (justreadid < -50) dwait (D_FATAL, "Caught in invalid item loop"); }
      /* A trip that ends while we are blind says nothing (5.3, 5.4): */
      /* sight then says this only if it is over (seed 903456) */
      else if (MATCH("the veil of darkness lifts")) { blinded=0; cosmic=0; }
      else if (MATCH("the scroll turns to dust*")) 
      { deletestuff (atrow, atcol); unset(SCAREM | STUFF); droppedscare--; }
      else if (MATCH("this potion tastes * dull")) infer (potion, "thirst quenching");
      else if (MATCH("this potion tastes pretty")) infer (potion, "thirst quenching");
      else if (MATCH("this potion tastes like apricot juice"))
      { infer (potion, "see invisible"); }
      else if (MATCH("this scroll seems to be blank")) infer (rscroll, "blank paper");
      else if (MATCH("the * bounces")) ;
      else if (MATCH("the * vanishes as it hits the ground"))
      { darkturns = 0; darkdir = NONE; targetmonster = 0; echoit=0; }
      else if (MATCH("there is something there*"))
      { if (!on (TRAP)) { set (STUFF); unset (USELESS); } }
      else if (MATCH("the munchies are interfering*")) ;
      else if (MATCH("the monsters around you freeze")) holdmonsters ();
      else if (MATCH("the monster freezes")) holdmonsters ();
      else if (MATCH("that's inedible*")) usesynch = 0; 
      else if (MATCH("that's undrinkable")) usesynch = 0;
      /* Rogue 3.4 and 3.6, of a trap: the tombstone comes next */
      else if (MATCH("the * killed you")) ;
      else unknown++;
      break;

    case 'u':
    case 'v':
      if (MATCH("version *")) echoit=0;
      else unknown++;
      break;

    case 'w':
      if (MATCH("what do you want*")) echoit=0;
      else if (MATCH("wield what*")) { echoit=0; wieldreply(); }
      /* PC Rogue asks "Which object do you want to wield?" and so on */
      else if (version == RV55A && MATCH("which object do you want to wield*"))
      { echoit=0; wieldreply(); }
      else if (version == RV55A && MATCH("which object do you want to drop*"))
      { echoit=0; dropreply(); }
      else if (version == RV55A && MATCH("which object do you want*")) echoit=0;
      else if (version == RV55A && MATCH("which direction*")) echoit=0;
      else if (MATCH("which monster*")) echoit=0;	/* See rampage */
      else if (MATCH("wielding a*")) echoit=0;
      else if (MATCH("wear what*")) echoit=0;
      else if (MATCH("what monster*")) echoit=0;
      else if (MATCH("wait, what's going*")) {infer(potion, "confusion"); confused=1;}
      /* Rogue 3.4 leaves the mimic in its disguise; one that cannot reach */
      /* us (we stand on scare monster) never shows itself: forget the     */
      /* "object" there and do not walk into it again (seed 813906)        */
      else if (MATCH("wait*that's a *"))
      { if (version < RV36A && movedir != NOTAMOVE)
        { deletestuff (atdrow (movedir), atdcol (movedir));
          unsetrc (CANGO | SAFE, atdrow (movedir), atdcol (movedir));
          setnewgoal ();
        }
      }
      else if (MATCH("what a*feeling*")) { infer(potion, "confusion"); confused=1; }
      else if (MATCH("what a*piece of paper")) infer (rscroll, "blank paper");
      /* All that Rogue 3.6 has to say of a wand that does nothing */
      else if (MATCH("what a bizarre schtick*")) infer (wand, "nothing");
      else if (MATCH("welcome to level *")) ;
      else if (MATCH("was wearing*")) ;
      else if (MATCH("what bulging muscles*")) ;
      /* A ring on each hand already, and we went to put one on */
      else if (MATCH("wearing two")) usesynch = 0;
      else if (MATCH("wearing *")) ;
      else unknown++;
      break;

    case 'x':
      unknown++;
      break;

    case 'y':
      if (MATCH("you hit*")) { echoit=0; didhit (); }
      /* PC Rogue: "You have defeated the hobgoblin" */
      else if (version == RV55A && MATCH("you have defeated the *"))
      { echoit=0; killed(res1); }
      else if (version == RV55A && MATCH("you have defeated it"))
      { echoit=0; killed("it"); }
      else if (MATCH("you miss*")) { echoit=0; didmiss (); }
      /* Rogue 5.4, a blind hero searching: a secret door, passage or trap */
      else if (MATCH("you found *")) ;
      else if (MATCH("you are starting to feel weak")) echoit=0;
      else if (MATCH("you are weak from hunger"))
      { echoit=0; if (version < RV36A) Ms[0] = hunger34 = 'W'; eatnow (); }
      else if (MATCH("you are being held")) beingheld=30;
      else if (MATCH("you can move again")) echoit=0;
      else if (MATCH("you are still stuck *")) nametrap (BEARTRP,HERE);
      /* Rogue 3.4 to 5.2 say only this of a potion of paralysis */
      else if (MATCH("you can't move")) { echoit=0; infer (potion, "paralysis"); }
      else if (MATCH("you can't carry anything else"))
      { echoit=0; set (STUFF); maxobj=objcount; }
      else if (MATCH("you*cursed*")) {echoit=0; curseditem ();}
      else if (MATCH("you can't")) echoit=0;
      /* What we went to wear, wield or zap is not what we took it for */
      else if (MATCH("you can't wear that")) usesynch = 0;
      else if (MATCH("you can't wield armor")) usesynch = 0;
      else if (MATCH("you can't throw it*")) usesynch = 0;
      else if (MATCH("you can't zap with that*")) usesynch = 0;
      else if (MATCH("you are already wearing some")) usesynch = 0;
      else if (MATCH("you aren't wearing any*")) usesynch = 0;
      else if (MATCH("you begin to feel greedy*")) infer (rscroll, "gold detection");
      else if (MATCH("you begin to feel better")) infer (potion, "healing");
      else if (MATCH("you begin to feel much better")) infer(potion, "extra healing");
      else if (MATCH("you begin to sense the presence of monsters"))
      { infer(potion, "monster detection"); }
      else if (MATCH("you feel a strange sense of loss")) ;
      else if (MATCH("you feel a wrenching sensation in your gut")) ;
      else if (MATCH("you feel stronger, now*")) infer (potion, "gain strength");
      else if (MATCH("you feel very sick now")) infer (potion, "poison");
      else if (MATCH("you feel momentarily sick")) infer (potion, "poison");
      else if (MATCH("you suddenly feel much more skillful"))
      { infer(potion, "raise level"); }
      else if (MATCH("your nose tingles*")) infer (rscroll, "food detection");
      else if (MATCH("you start to float in the air"))
      { infer (potion, "levitation"); floating=1; }
      else if (MATCH("you're floating off the ground!")) floating=1;
      else if (MATCH("you float gently to the ground")) floating=0;
      else if (MATCH("you feel yourself moving much faster"))
      { infer (potion, "haste self");
        /* PC Rogue's haste gives no moves: monsters move as often */
        if (fainted) fainted = 0; else if (version != RV55A) hasted = 1; }
      else if (MATCH("you feel yourself slowing down")) 
      { hasted = 0; doublehasted = 0; }
      /*
       * A second potion of haste ends the haste.  Rogue 3.6 and 4.22 go
       * on to say "you feel yourself moving much faster" all the same.
       */
      else if (MATCH("you faint from exhaustion"))
      { if (cheat && version == RV36A) doublehasted = 1;
        else { hasted = 0; fainted = (version == RV36A || version == RV42A); }
      }
      else if (MATCH("you feel less confused now")) confused = 0;
      else if (MATCH("you feel less trip*")) confused = 0;
      else if (MATCH("your * vanishes as it hits the ground"))
      { darkturns = 0; darkdir = NONE; echoit=0; }
      else if (MATCH("your hands begin to glow *"))
      { infer (rscroll, "monster confusion"); redhands = 1; }
      else if (MATCH("your hands stop glowing *")) redhands = 0;
      else if (MATCH("you feel as if somebody is watching over you") ||
               MATCH("you feel in touch with the universal onenes")) 
      { infer (rscroll, "remove curse");
	if (cursedarmor)  {forget (currentarmor, CURSED);  cursedarmor=0;}
	if (cursedweapon) {forget (currentweapon, CURSED); cursedweapon=0;}
	if (cursedleft)   {forget (leftring, CURSED);      cursedleft=0;}
	if (cursedright)  {forget (rightring, CURSED);     cursedright=0;}
        newarmor = newweapon = 1; }
      /* PC Rogue's scroll of vorpalize weapon, and a second one */
      else if (version == RV55A && MATCH("your * gives off a flash"))
      { char functionchar ();
        if (functionchar (lastcmd) == 'r')
        { infer (rscroll, "vorpalize weapon");
          plusweapon (); newweapon = 1;			/* +1,+1 too */
          if (currentweapon != NONE && inven[currentweapon].str)
          { strncpy (vorpalized, inven[currentweapon].str, 63); vorpalized[63] = '\0'; }
        }
      }
      else if (version == RV55A && MATCH("your * vanishes in a puff of smoke"))
      { infer (rscroll, "vorpalize weapon"); usesynch = 0; }
      else if (MATCH("your armor weakens"))
      { if (currentarmor != NONE) inven[currentarmor].phit--;
        if (gushed) { gushed=0; nametrap (WATERAP,HERE); } }
      else if (MATCH("your armor is covered by a shimmering * shield"))
      { infer (rscroll, "protect armor"); protected++;
	remember (currentarmor, PROTECTED); }
      else if (MATCH("your armor glows * for a moment"))
      { infer (rscroll, "enchant armor");
        if (currentarmor != NONE) inven[currentarmor].phit++;
        cursedarmor = 0; newarmor = 1; }
      else if (MATCH("your * glows * for a moment"))
      { infer (rscroll, "enchant weapon"); plusweapon (); newweapon = 1; }
      else if (MATCH("you hear a high pitched humming noise")) 
      { infer (rscroll, "aggravate monsters"); wakemonster (9); aggravated = 1; }
      /* PC Rogue laughs too at vorpalize weapon read with no weapon */
      else if (MATCH("you hear maniacal laughter*"))
      { if (version != RV55A ||
            currentweapon != NONE &&
            (inven[currentweapon].type == hitter ||
             inven[currentweapon].type == thrower ||
             inven[currentweapon].type == missile))
          infer (rscroll, "scare monster");
      }
      else if (MATCH("you hear a faint cry*")) infer (rscroll, "create monster");
      else if (MATCH("you fall asleep")) infer (rscroll, "sleep");
      else if (MATCH("you have been granted the boon of genocide"))
      { infer (rscroll, "genocide"); echoit=0; rampage (); }
      else if (MATCH("you have a tingling feeling")) infer (wand, "drain life");
      else if (MATCH("you are too weak to use it")) infer (wand, "drain life");
      else if (MATCH("you begin to feel greedy")) infer (rscroll, "gold detection");
      else if (MATCH("you feel a pull downward")) infer (rscroll, "gold detection");
      else if (MATCH("you begin to feel a pull downward"))
      { infer (rscroll, "gold detection"); }
      else if (MATCH("you are caught *")) nametrap (BEARTRP,HERE);
      else if (MATCH("your purse feels lighter")) ;
      else if (MATCH("you suddenly feel weaker")) ;
      else if (MATCH("you must identify something")) ;
      else if (MATCH("you have a * feeling for a moment, then it passes"))
      { if (version == RV42A || version == RV52A)
        { infer (potion, "magic detection"); } }
      else if (MATCH("you have a * feeling for a moment"))
      { if (version == RV42A || version == RV52A)
        { infer (potion, "monster detection"); } }
      else if (MATCH("you are transfixed")) washit ("floating eye");
      else if (MATCH("you are frozen")) washit ("ice monster");
      else if (MATCH("you faint"))
      { extern int faintcount; faintcount++; echoit=0; if (version < RV36A) { Ms[0] = hunger34 = 'F'; eatnow (); } }
      else if (MATCH("you freak out")) echoit = 0;
      else if (MATCH("you fell into a trap!")) ;
      else if (MATCH("yum*")) echoit=0;
      else if (MATCH("yuk*")) echoit=0;
      else if (MATCH("you sense the presence of magic*"))
      { echoit=0; infer (potion, "magic detection"); }
      else unknown++;
      break;

    case 'z':
      if (MATCH("zap with what*")) echoit=0;
      else unknown++;
      break;

    default:
      if (MATCH( "* gold pieces")) { echoit=0; countgold (res1); }
      else if (MATCH("(mctesq was here)")) echoit=0;
      /* Rogue 3.4, asked to inventory an item we do not have */
      else if (MATCH("'*' not in pack")) echoit=0;
      /* Rogue 5.4 says "'x' is not a valid item" for "that's not a valid item" */
      else if (MATCH("'*' is not a valid item"))
      { echoit = justreadid < 1; if (justreadid-- == 0) sendnow (" *");
        if (justreadid < -50) dwait (D_FATAL, "Caught in invalid item loop"); }
      else if (MATCH("'*'*: *")) { echoit=0; mapcharacter (*res1, res3); }
      else if (*mess == '+' || *mess == '-' || ISDIGIT (*mess)) ;
      else unknown++;      
      break;
  }

  /* Log unknown or troublesome messages */
  if (morecount > 29950) dwait (D_WARNING, "More loop msg '%s'", mess);
  else if (unknown)	dwait (D_WARNING, "Unknown message '%s'", mess);

  /* Send it to dwait; if dwait doesnt print it (and echo is on) echo it */
  if (echoit & !dwait (D_MESSAGE, "%s", mess))
    saynow ("%s", mess);
}

/* 
 * smatch: Given a data string and a pattern containing one or
 * more embedded stars (*) (which match any number of characters)
 * return true if the match succeeds, and set res[i] to the
 * characters matched by the 'i'th *.
 */

smatch (dat, pat, res)
register char *dat, *pat, **res;
{ register char *star = 0, *starend, *resp;
  int nres = 0;

  while (1)
  { if (*pat == '*')
    { star = ++pat; 			     /* Pattern after * */
      starend = dat; 			     /* Data after * match */
      resp = res[nres++]; 		     /* Result string */
      *resp = '\0'; 			     /* Initially null */
    }
    else if (*dat == *pat) 		     /* Characters match */
    { if (*pat == '\0') 		     /* Pattern matches */
	return (1);
      pat++; 				     /* Try next position */
      dat++;
    }
    else
    { if (*dat == '\0') 		     /* Pattern fails - no more */
	return (0); 			     /* data */
      if (star == 0) 			     /* Pattern fails - no * to */
	return (0); 			     /* adjust */
      pat = star; 			     /* Restart pattern after * */
      *resp++ = *starend; 		     /* Copy character to result */
      *resp = '\0'; 			     /* null terminate */
      dat = ++starend; 			     /* Rescan after copied char */
    }
  }
}

/*
 * namedbyidentify: Rogue has named the thing an identify scroll was read
 * on, "g) A scroll of remove curse".  In Rogue 3.4, where scrolls do not
 * stack, another "scroll titled 'orgmizum wexbek er'" in the pack is one
 * of remove curse too.  The line does not give the title, so we kept it
 * for that thing and read the other as an unknown scroll.  Name every
 * other thing of that title, and the next one picked up.
 */

namedbyidentify (ipos)
int ipos;
{ register int i;
  char *realname ();

  if (*idname && ipos >= 0 && ipos < invcount &&
      inven[ipos].type == idtype && inven[ipos].str != NULL &&
      itemis (ipos, KNOWN) && !streq (inven[ipos].str, idname))
  { if (*realname (idtype, idname) == '\0')
      infername (idtype, 0, idname, inven[ipos].str);
    for (i = 0; i < invcount; i++)
      if (i != ipos && inven[i].type == idtype && inven[i].str != NULL &&
          streq (inven[i].str, idname))
      { strcpy (inven[i].str, inven[ipos].str);
        remember (i, KNOWN);
      }
  }
  *idname = '\0';
}

/*
 * zapping: true if the last command we sent zapped a wand.
 */

zapping ()
{ return (*lastcmd == (version < RV42A ? 'p' : 'z'));
}

/*
 * zapunknown: true if the last command zapped a wand we did not know yet.
 * Only then can a bolt name it: a dragon we cannot see breathes "the
 * flame" in the turn we zap, and infer() renamed even a wand we knew.
 */

zapunknown ()
{ return (zapping () && lastwand >= 0 && lastwand < invcount &&
          !itemis (lastwand, KNOWN));
}

/*
 * eatnow: Rogue says we are weak from hunger, so eat without waiting to
 * be asked.  But if a command of ours is still on its way to Rogue, the
 * pack will change twice before we hear of the first change: an identify
 * scroll has us take the thing identified out of our list, and put it
 * back at its letter when Rogue names it.  With the food gone by then,
 * that letter is one too far along, two things change places in our
 * list, and we read or quaff the wrong one.  The same comes of a thing
 * picked up whose message follows in the same reply, "You are weak from
 * hunger--More--" and then "A crossbow bolt. (n)": Rogue's letter was
 * given before the food went, and ours after.  So look at the pack again,
 * once the food is eaten; it happens once a meal.
 */

eatnow ()
{ usesynch = 0;
  eat ();
}

/*
 * readident: read an identify scroll.
 */

readident (name)
char *name;
{ int obj; char id = '*';	/* Default is "* for list" */

  /*
   * An identify scroll we did not mean to read as one: our letters had
   * slipped, and it was not the scroll we chose.  Pick something to
   * identify now, as for an unknown scroll, rather than stop the game
   * (a hero of PC Rogue, level 11, after dropping a scroll and picking
   * it up again, seed 1038959); the pack is looked at again after.
   */
  if (!replaying && (version < RV53A || version == RV55A) &&
      (nextid < LETTER (0) || nextid > LETTER (invcount))) 
  { dwait (D_WARNING, "Readident: nextid %d, afterid %d, invcount %d.",
           nextid, afterid, invcount);
    nextid = afterid = LETTER (pickident (NONE));
    usesynch = 0;
  }

  infer (rscroll, name);		/* Record what kind of scroll this is */

  if (version < RV53A)		/* Rogue 3.6, Rogue 5.2 */
  { /*
     * Assume object gone, the whole of it: Rogue's answer to the 'I'
     * below puts it back, all of a stack, "2 scrolls of remove curse".
     * Of a stack we took away one, the answer went in beside it, and
     * from there every letter was one out.
     */
    if (afterid >= LETTER (0) && afterid < LETTER (invcount))
    { inven[OBJECT (afterid)].count = 1;
      idtype = inven[OBJECT (afterid)].type;	/* See namedbyidentify */
      strcpy (idname, inven[OBJECT (afterid)].str ? inven[OBJECT (afterid)].str : "");
    }
    deleteinv (OBJECT (afterid));
    /*
     * The ';' sent with the space that cleared the last --More-- has
     * been taken as an item letter, and Rogue complains and waits at
     * another --More--.  Answer that one here, where getrogue cannot
     * see it and answer it too, and end with the ';' that marks the
     * end of Rogue's reply.  Then any --More-- that follows, such as
     * a monster attacking, is answered once and we stay in step.
     *
     * Rogue 3.4 and 3.6 ask in the same way.  Left to getrogue, that
     * --More-- is answered a second time with a space, an escape and
     * a ';': a turn spent resting, and in Rogue 3.4 an "Illegal
     * command '^['" that puts us a reply out of step.
     */
    if (!replaying)
    { waitfor ("--More--");
      sendnow (" %c;", nextid);		/* Identify it */
    }
    else
      sendnow (" %c", nextid);		/* Identify it */
    send ("I%c", afterid);		/* Generate a message about it */
    knowident = identifying = 1;	/* Set variables */
  }
  /*
   * PC Rogue has the one identify scroll of Rogue 5.2, and its letters
   * roll as there, so it is the one we chose before we read it; but it
   * names it as 5.3 does, without its letter.  Our ';' is no letter
   * either, and Rogue says so: answer that, and then give the letter.
   */
  else if (version == RV55A)
  { if (!replaying)
    { char *r;

      waitfor (" More ");		/* "Range is 'a' to 'f'" of our ';' */
      /* If our pack has drifted, Rogue's range is the one to trust */
      if ((r = strstr (screen[0], "to '")) != NULL && r[4] >= 'a' &&
          (nextid < 'a' || nextid > r[4]))
        nextid = 'a';
      sendnow (" %c;", nextid);
    }
    else
      sendnow (" %c", nextid);
    usesynch = 0; justreadid = 1;
    if (nextid >= LETTER (0) && nextid < LETTER (invcount))
    { idpending = nextid;
      idtype = inven[OBJECT (nextid)].type;
      strcpy (idname, inven[OBJECT (nextid)].str ? inven[OBJECT (nextid)].str : "");
    }
  }
  else				/* Rogue 5.3 */
  { if (streq (name, "identify scroll"))
    { if ((obj = unknown (rscroll)) != NONE || (obj = have (rscroll)) != NONE)
        id = LETTER (obj);
    }
    else if (streq (name, "identify potion"))
    { if ((obj = unknown (potion)) != NONE || (obj = have (potion)) != NONE)
        id = LETTER (obj);
    }
    else if (streq (name, "identify armor"))
    { if ((obj = unknown (armor)) != NONE || (obj = have (armor)) != NONE)
        id = LETTER (obj);
    }
    else if (streq (name, "identify weapon"))
    { if ((obj = unknown (hitter)) != NONE ||
	  (obj = unknown (thrower)) != NONE || 
          (obj = unknown (missile)) != NONE ||
	  (obj = have (hitter)) != NONE ||
          (obj = have (thrower)) != NONE ||
	  (obj = have (missile)) != NONE)
        id = LETTER (obj);
    }
    else if (streq (name, "identify ring, wand or staff"))
    { if ((obj = unknown (ring)) != NONE || (obj = unknown (wand)) != NONE ||
          (obj = have (ring)) != NONE    || (obj = have (wand)) != NONE)
        id = LETTER (obj);
    }
    else dwait (D_FATAL, "Unknown identify scroll '%s'", name);

    waitfor ("not a valid item"); waitfor ("--More--");
    sendnow (" %c;", id);		/* Pick an object to identify */
    usesynch = 0; justreadid=1;		/* Must reset inventory */
    if (id != '*')			/* Rogue's answer names this one */
    { idpending = id;
      idtype = inven[OBJECT (id)].type;
      strcpy (idname, inven[OBJECT (id)].str ? inven[OBJECT (id)].str : "");
    }
  }

  newring = newweapon = 1; afterid = nextid = '\0';
}

/*
 * dropreply: issue reply for drop request
 */

int dropreply ()
{
  if (version == RV55A && !dropid) return;	/* Answered already (PC Rogue) */
  if (!replaying &&
      (dropid < LETTER (0) || dropid > LETTER (invcount)))
  { dwait (D_FATAL, "Dropreply: dropid %d, invcount %d.",
           dropid, invcount); }

  /* nextid and afterid are not setup during replay. */
  if (!replaying)
  {
    waitfor (version == RV55A ? " More " : "--More--");	/* our ';' was no item */
    sendnow(" ");
    waitfor ("(* for list):");
    sendnow ("%c;", dropid);          /* Drop it */
  }

  setrc (STUFF | USELESS, atrow, atcol);
  deleteinv (OBJECT (dropid));
  if (version == RV55A) dropid = 0;
}

/*
 * wieldreply: issue reply for wield request
 */

int wieldreply ()
{
  int neww = wieldid;
  if (version == RV55A && !wieldid) return;	/* Answered already (PC Rogue) */
  usemsg ("About to wield", OBJECT(neww));

  if (!replaying &&
      (wieldid < LETTER (0) || wieldid > LETTER (invcount)))
  { dwait (D_FATAL, "Wieldreply: wieldid %d, invcount %d.",
           wieldid, invcount); }

  if (!replaying)
  {
    waitfor (version == RV55A ? " More " : "--More--");	/* our ';' was no item */
    sendnow(" ");
    waitfor ("(* for list):");
    sendnow ("%c;", wieldid);          /* Wield it */
  }
  if (version == RV55A) wieldid = 0;

  if (currentweapon != NONE)
    forget (currentweapon, INUSE);

  lastdrop = currentweapon;

  /* Wieldid is a letter, and when replaying a log it was never set */
  currentweapon = (neww >= LETTER (0) && neww < LETTER (MAXINV)) ?
                  OBJECT (neww) : NONE;

  remember (currentweapon, INUSE);

  usingarrow = (currentweapon != NONE &&
                inven[currentweapon].type == missile);
  goodweapon = (weaponclass (currentweapon) >= 100);

  badarrow = goodarrow = poorarrow = hitstokill = 0;
  newweapon = 1;
  setbonuses ();
  usesynch = 0;
}

/*
 * rampage: read a scroll of genocide.
 *
 * Name the monster that kills most deep down: from the live loops'
 * deaths (2026-11-18), what kills most below level 20, by version, and
 * nearer the bottom what kills most from where we are: below 22, and
 * below 24.  A scroll spent on what stops weaker heroes earlier helps
 * games that are lost anyway; this one is for the games that could win.
 * Deeper, the dragons, purple worms and jabberwocks count for more.
 * Climbing in PC Rogue, what killed heroes started on level 26 with the
 * Amulet.  Then the old list, as before.
 */

static char *genolist ()
{ static char *l34[3] = { "UXDIV", "UDXIP", "UDXPI" };
  static char *l36[3] = { "UXDIV", "UDXIV", "UDXIP" };
  static char *l42[3] = { "UPXDI", "PUDXI", "PUDXI" };
  static char *l52[3] = { "UPXDI", "PDUXI", "PDUXI" };
  static char *l53[3] = { "GMUJD", "GJDMU", "DJGMU" };
  static char *l54[3] = { "GMUJD", "GJMDU", "JGMDU" };
  static char *l55[3] = { "GMUPJ", "GMJUD", "JMGDU" };
  int deep = (Level >= 24) ? 2 : (Level >= 22) ? 1 : 0;

  if (version == RV55A && have (amulet) != NONE) return ("MGJDU");
  switch (version)
  { case RV34A: return (l34[deep]);
    case RV36A: return (l36[deep]);
    case RV42A: return (l42[deep]);
    case RV52A: case RV52B: return (l52[deep]);
    case RV53A: return (l53[deep]);
    case RV54A: return (l54[deep]);
    case RV55A: return (l55[deep]);
  }
  return ("");
}

rampage ()
{ char monc = 0, *l;
  int pass;

  /* The list for our depth, then the old one, skipping what is gone */
  for (pass = 0; pass < 2 && !monc; pass++)
    for (l = pass ? genocide : genolist (); *l; l++)
    { if (strchr (genocided, *l)) continue;

      /* Do not waste genocide on stalkers if we have the right ring */
      if ((streq (monname (*l), "invisible stalker") ||
           streq (monname (*l), "phantom")) &&
          havenamed (ring, "see invisible") != NONE)
        continue;

      /* Do not waste genocide on rusties if we have the right ring */
      if ((streq (monname (*l), "rust monster") ||
           streq (monname (*l), "aquator")) &&
          havenamed (ring, "maintain armor") != NONE)
        continue;

      monc = *l; break;
    }

  /* If we found a monster, send his character, else send ESC */
  if (monc)
  { int n = strlen (genocided);
    saynow ("About to rampage against %s", monname (monc));
    sendnow (" %c;", monc);	/* Send the monster */

    /* Add to the list of 'gone' monsters */
    if (n < 98) { genocided[n] = monc; genocided[n+1] = '\0'; }
  }
  else
  { dwait (D_ERROR, "Out of monsters to genocide!");
    sendnow (" %c;", ESC);	/* Cancel the command */
  }
}

/*
 * curseditem: the last object we tried to drop (unwield, etc.)  was cursed.
 *
 * Note that cursed rings are not a problem since we only put on
 * Good rings we have identified, so dont bother marking rings.
 */

curseditem ()
{ usesynch = 0;    /* Force a reset inventory */

  /* lastdrop is index of last item we tried to use which could be cursed */
  if (lastdrop != NONE && lastdrop < invcount)
  { remember (lastdrop, CURSED);

    /* Is our armor cursed? */
    if (inven[lastdrop].type == armor)
    { currentarmor = lastdrop; cursedarmor = 1; return; }
    
    /* Is it our weapon (may be wielding a hitter or a bogus magic arrow)? */
    else if (inven[lastdrop].type==hitter || inven[lastdrop].type==missile)
    { currentweapon = lastdrop; cursedweapon = 1; return; }

    /* A ring we could not take off is still on its hand */
    else if (inven[lastdrop].type == ring && lasthand == 'l')
    { leftring = lastdrop; cursedleft = 1; return; }
    else if (inven[lastdrop].type == ring && lasthand == 'r')
    { rightring = lastdrop; cursedright = 1; return; }
  }

  /* Dont know what was cursed, so assume the worst */
  cursedarmor=1;
  cursedweapon=1; 
}

/* 
 * First copy the title of the last scroll into the appropriate slot,  
 * then find the real name of the object by looking through the data
 * base, and then zap that name into all of the same objects 
 */

int infer (s, objname)
stuff s;
char *objname;
{ register int i;

  if (s == rscroll) silentread[0] = '\0';	/* the scroll said what it was */

  /* Use streq so `tan' and `tangerine' are different. */
  if (*lastname && *objname && !streq (objname, lastname))
  { infername (s, 1, lastname, objname);
  
    for (i=0; i<MAXINV; i++)
      if (s == inven[i].type && streq (inven[i].str, lastname))
      { strcpy (inven[i].str, objname);
        remember (i, KNOWN);
      }
  }  
}

/*
 * Killed: called whenever we defeat a monster.
 */

killed (monster)
register char *monster;
{ register int m = 0, mh = 0;

  /* Find out what we really killed */
  if (!cosmic && !blinded && targetmonster>0 && streq (monster, "it"))
  { monster = monname (targetmonster); }
  if ((mh = getmonhist (monster, 0)) != NONE)
  { monster = monhist[mh].m_name; m = monsternum (monster); }

  /* Tell the user what we killed */
  dwait (D_BATTLE | D_MONSTER, "Killed '%s'", monster);

  /* If cheating against Rogue 3.6, check out our arrow */
  if (version < RV42A && cheat)
  { if (usingarrow && hitstokill > 1 && !beingstalked && goodarrow < 20)
    { saynow ("Oops, bad arrow...");
      newweapon = badarrow = 1; remember (currentweapon, WORTHLESS); }
    else if (usingarrow) goodarrow++;
  }

  /* Echo the number arrows we pumped into him */
  if (mh >=0 && mhit+mmiss > 0 && mtarget == mh)
    dwait (D_BATTLE | D_MONSTER, "%d out of %d missiles hit the %s", 
           mhit, mhit+mmiss, monster);

  /* If we killed it by hacking, add the result to long term memory */
  if (hitstokill > 0 && mh != NONE)
    addstat (&monhist[mh].htokill, hitstokill); 

  /* If we killed it with arrows, add that fact to long term memory */
  if (mhit > 0 && mh != NONE)
    addstat (&monhist[mh].atokill, mhit);

  /* Stop shooting arrows if we killed the right monster */
  if (targetmonster == (m+'A'-1))
  { darkturns = 0; darkdir = NONE; targetmonster = 0; }

  goalr = goalc = NONE;			/* Clear old movement goal */
  monkilled[m]++; totalkilled++;	/* Bump kill count */
  hitstokill = mhit = mmiss = 0;	/* Clear indiviual monster stats */
  mtarget = NONE;			/* Clear target */
  beingheld = cancelled = 0;		/* Clear flags */

  /* If we killed an invisible, assume no more invisible around */
  if (!cosmic && !blinded &&
      (streq (monster, "invisible stalker") || streq (monster, "phantom")))
    beingstalked = 0;
}

/*
 * washit: Record being hit by a monster.
 */

washit (monster)
char *monster;
{ register int mh = 0, m = 0;

  /* Find out what really hit us */
  if ((mh = getmonhist (monster, 1)) != NONE)
  { monster = monhist[mh].m_name; m = monsternum (monster); }

  dwait (D_MONSTER, "was hit by a '%s'", monster);

  timeshit++;			/* Bump global count */
  if (m>0) wakemonster(-m);	/* Wake him up */
  else if (cosmic) wakeadjacent ();	/* Hallucinating: one of them */
  terpbot ();			/* Hit points changed, read bottom */

  /* Add data about the event to long term memory */
  if (mh != NONE)
  { addprob (&monhist[mh].theyhit, SUCCESS);
    /*
     * A monster that does no damage did none: what we lost came from
     * another hitting in the same turn, whose message came first.  Nor
     * count what we lost while zapping what may be a wand of drain life.
     */
    if (!(lastdamage > 0 &&
          (streq (monster, "aquator") || streq (monster, "rust monster") ||
           streq (monster, "nymph") || streq (monster, "floating eye") ||
           streq (monster, "ice monster") ||
           (zapping () && (Hp + lastdamage) / 2 <= lastdamage))))
      addstat (&monhist[mh].damage, lastdamage);
    analyzeltm ();
  }
}

/*
 * wasmissed: Record being missed by a monster.
 */

wasmissed (monster)
char *monster;
{ register int mh = 0, m = 0;

  /* Find out what really missed us */
  if ((mh = getmonhist (monster, 1)) != NONE)
  { monster = monhist[mh].m_name; m = monsternum (monster); }

  dwait (D_MONSTER, "was missed by a '%s'", monster);

  timesmissed++;		/* Bump global count */
  if (m>0) wakemonster(-m);	/* Wake him up */
  else if (cosmic) wakeadjacent ();	/* Hallucinating: one of them */

  /* Add data to long term memory */
  if (mh != NONE)
  { addprob (&monhist[mh].theyhit, FAILURE);
    analyzeltm ();
  }
}

/*
 * didhit: Record hitting a monster.
 */

didhit ()
{ register int m = 0;

  didfight = 1;

  /* Record our hit */
  if (!cosmic && lastmonster > 0 && lastmonster <= 26) m = lastmonster;

  hits++; hitstokill++;
  addprob (&monhist[monindex[m]].wehit, SUCCESS);

  /* From Rogue 5.2 on a blow with a staff of striking drains it */
  if (wielding (wand) && version >= RV52A)
  { inven[currentweapon].charges--; newweapon++; }
}

/*
 * didmiss: Record missing a monster.
 */

didmiss ()
{ register int m = 0;

  didfight = 1;

  /* Record our miss */
  if (!cosmic && lastmonster > 0 && lastmonster <= 26) m = lastmonster;

  misses++;
  addprob (&monhist[monindex[m]].wehit, FAILURE);

  if (usingarrow && goodarrow < 20)
  { newweapon = badarrow = 1; remember (currentweapon, WORTHLESS); }
}

/*
 * mshit: Record hitting a monster with a missile.
 */

mshit (monster)
char *monster;
{ register int mh;

  /* Arching in a dark room? */
  if (!cosmic && !blinded && targetmonster > 0 && streq (monster, "it"))
    monster = monname (targetmonster);

  /* Add data about the event to long term memory */
  if ((mh = getmonhist (monster, 0)) < 0) return;
  { addprob (&monhist[mh].arrowhit, SUCCESS);
    if (mh == mtarget) { mhit++; }
    else { mhit=1; mmiss = 0; mtarget=mh; }
  }
}

/*
 * msmiss: Record missing a monster with a missile.
 */

msmiss (monster)
char *monster;
{ register int mh;

  /* Arching in a dark room? */
  if (!cosmic && !blinded && targetmonster > 0 && streq (monster, "it"))
    monster = monname (targetmonster);

  /* Add data about the event to long term memory */
  if ((mh = getmonhist (monster, 0)) < 0) return;
  { addprob (&monhist[mh].arrowhit, FAILURE);
    if (mh == mtarget) { mmiss++; }
    else { mmiss=1; mhit=0; mtarget=mh; }
  }
}

/*
 * Countgold: called whenever msg contains a message about the number
 *            of gold pieces we just picked up. This routine keeps
 *            statistics about the amount of gold picked up.
 */

countgold (amount)
register char *amount;
{ int pot;

  if ((pot = atoi (amount)) > 0)
  { sumgold += pot; sumsqgold += pot*pot; numgold ++; }
}

/* 
 * Summary: print a summary of the game.
 */

summary (f, sep)
FILE *f;
char sep;
{ register int m;
  char s[1024], *monname ();

  /* Added to, never past s: long monster names ran over it */
  sprintf (s, "Monsters killed:%c%c", sep, sep);

  for (m=0; m<=26; m++)
    if (monkilled[m] > 0)
    { appendf (s, sizeof (s), "\t%d %s%s%c", monkilled[m],  monname (m+'A'-1),
               plural (monkilled[m]), sep);
    }

  appendf (s, sizeof (s), "%cTotal: %d%c%c", sep, totalkilled, sep, sep);

  appendf (s, sizeof (s), "Hit %d out of %d times, was hit %d out of %d times.%c",
           hits, misses+hits,
           timeshit, timesmissed+timeshit, sep);

  if (numgold > 0)
    appendf (s, sizeof (s), "Gold %d total, %d pots, %d average.%c",
             sumgold, numgold, (sumgold*10+5) / (numgold*10), sep);

  if (f == NULL)
    addstr (s);
  else
    fprintf (f, "%s", s);
}

/*
 * versiondep: Set version dependent variables.
 */

versiondep ()
{
  /*
   * PC Rogue: the order the deep levels kill us in.  Started on level 26
   * with the Amulet, heroes died to the medusa 138 times in 400, the
   * griffin 92, the jabberwock 71 and the dragon 57.
   */
  if (version == RV55A)		genocide = "MGJDU";
  else if (version >= RV53A)	genocide = "DMJGU";
  else if (version >= RV42A)	genocide = "UDVPX";
  else				genocide = "UXDPW";  

  analyzeltm ();
}

/* 
 * getmonhist: Retrieve the index in the history array of a monster,
 * taking our status into account.  This code is responsible for determining
 * when we are being stalked by an invisible monster.
 */

getmonhist (monster, hitormiss)
char *monster;
int hitormiss;
{ if (cosmic || blinded)
  { return (findmonster ("it")); }
  else
  { if (streq (monster, "it") && hitormiss)
    { if (version < RV53A)
      { if (! seemonster ("invisible stalker")) beingstalked=INVHIT;
        return (findmonster ("invisible stalker"));
      }
      else
      { if (! seemonster ("phantom")) beingstalked=INVHIT;
	return (findmonster ("phantom"));
      }
    }
    else
    { if (version < RV52B && streq (monster, "invisible stalker") &&
          ! seemonster (monster))
	beingstalked = INVHIT;
      /* PC Rogue names the phantom it says nothing of on the map */
      if (version == RV55A && streq (monster, "phantom") && hitormiss &&
          ! seemonster (monster))
	beingstalked = INVHIT;
      return (findmonster (monster));
    }
  }
}
