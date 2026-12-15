/*
 * io.c: Rog-O-Matic XIV (CMU) Tue Mar 19 21:00:11 1985 - mlm
 * Copyright (C) 1985 by A. Appel, G. Jacobson, L. Hamey, and M. Mauldin
 *
 * This file contains all of the functions which deal with the real world.
 */

# include <curses.h>
# include <errno.h>
# include <ctype.h>
# include <signal.h>
# include <sys/ioctl.h>
# include <sys/select.h>
# include <sys/wait.h>

# include "install.h"

# if defined(BSD41) || !defined(BSD42)
#     include <time.h>
# else
#     include <sys/time.h>
# endif

# include "types.h"
# include "globals.h"
# include "termtokens.h"

# define READ	0

/*
 * Charonscreen returns the current character on the screen (using
 * curses(3)).  This macro is based on the winch(win) macro.
 */
# define charonscreen(X,Y)   mvinch(X,Y)

char *month[] = 
{ "Jan", "Feb", "Mar", "Apr", "May", "Jun",
  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

static char screen00 = ' ';

/* Constants */

# define SENDQ 256

/* The command queue */

char  queue[SENDQ];             /* To Rogue */
int   head = 0, tail = 0;
int   illcmd = 0;               /* Set by terpmes on 'Illegal command' */
/*
 * roguewaiting: True if Rogue has read everything we sent and is
 * asleep waiting for its next key.  The kernel tells us which system
 * call our child is in: a read (call 0) of its input (descriptor 0).
 */

static int roguewaiting ()
{ char name[64], state = '?';
  long call = -1, fd = -1;
  FILE *f;

  if (rogpid <= 0) return (0);

  sprintf (name, "/proc/%d/syscall", rogpid);
  if ((f = fopen (name, "r")) == NULL) return (0);
  if (fscanf (f, "%ld %lx", &call, (unsigned long *) &fd) != 2) call = -1;
  fclose (f);
  if (call != 0 || fd != 0) return (0);

  sprintf (name, "/proc/%d/stat", rogpid);
  if ((f = fopen (name, "r")) == NULL) return (0);
  if (fscanf (f, "%*d %*s %c", &state) != 1) state = '?';
  fclose (f);
  if (state != 'S') return (0);

  /* Anything Rogue wrote before it went to sleep comes first */
  { fd_set fds;
    struct timeval tv;

    FD_ZERO (&fds); FD_SET (fileno (frogue), &fds);
    tv.tv_sec = 0; tv.tv_usec = 0;
    return (select (fileno (frogue) + 1, &fds, NULL, NULL, &tv) == 0);
  }
}

/*
 * msgend: the column just past the text on the message line (before PC
 * Rogue's repeat count at column 75, which is no text of a message).
 */

static int msgend ()
{ register int i;

  for (i = (version == RV55A) ? 75 : 80; i > 0 && screen[0][i-1] == ' '; i--) ;
  return (i);
}

/*
 * pcwindow: PC Rogue puts some things in a window over the map, under a
 * "--More--" (what magic detection or a scroll of food detection finds,
 * where a cursed thing is a '+' like a door), and clears the screen to
 * put the map back.  Until then, what it draws is not the map.
 */

int pcwindow = 0;
int waited = 0;		/* waitfor has read from Rogue (since we said not) */

/*
 * Getrogue: Sensory interface.
 *
 * Handle grungy low level terminal I/O. Getrogue reads tokens from the
 * Rogue process and interprets them, making the screen array an image of
 * the rogue level. Getrogue returns when the string waitstr has been read
 * and either the cursor is on the Rogue '@' or some other condition
 * implies that we have synchronized with Rogue.
 */

getrogue (waitstr, onat)
char *waitstr;                          /* String to synchronize with */
int   onat;                             /* 0 ==> Wait for waitstr 
                                           1 ==> Cursor on @ sufficient 
                                           2 ==> [1] + send ';' when ever
                                           we eat a --More-- message */
{ int   botprinted = 0, wasmapped = didreadmap, r, c, pending ();
  register int i, j;
  char  *s, *m, *q, *d, *call, *callfsm;
  int *doors, ch, getroguetoken();
  char commandarg ();
  static moved = 0;
  static int lastrow = -1;		/* Row of the last cursor motion */
  int terped = 0;			/* Message already interpreted */
  int newmsg = 0;			/* New text on the message line */
  int resent = 0;			/* Times we asked Rogue again */
  int quiet = 0;			/* Looks that found Rogue waiting */
  int pend = 0;				/* Message waits for the map */
  int aftermore = 0;			/* We answered a --More-- */
  int againlen = 0;			/* Length of a message read again */
  /* PC Rogue says " More " where the others say "--More--", and its
     tombstone has grass of its own */
  char *morefsm = (version == RV55A) ? " More " : "More--";
  char *m2 = "More--";			/* PC Rogue's other one */
  char *m3 = " Cont ";			/* and its third */
  char *moretxt = (version == RV55A) ? " More " : "--More--";
  char *grass = (version == RV55A) ? "_\\/(\\/)/(\\/" : ")______";
  int morelen = strlen (moretxt);

  newdoors = doorlist;			/* no new doors found yet */
  atrow0 = atrow; atcol0 = atcol;	/* Save our current posistion */
  s = waitstr;				/* FSM to check for the wait msg */
  m = morefsm;				/* FSM to check for '--More--' */
  callfsm = (version == RV55A) ? "call it?" : "Call it:";	/* PC Rogue: "What do you
					   want to call it? " */
  call = callfsm;			/* FSM to check for 'Call it:' */
  /* PC Rogue moves the cursor past the space after its prompt */
  q = (version == RV55A) ? "(* for list):" : "(* for list): ";
  d = grass;				/* FSM to check for tombstone grass */

  if (moved)				/* If we moved last time, put any */
  { sleepmonster (); moved = 0; }	/* Old monsters to sleep */

  illcmd = 0;
  /* While we have not reached the end of the Rogue input, read */
  /* characters from Rogue and figure out what they mean.       */
  while ((*s) || (onat && row == 0))
  { /* Stop once the 'Illegal command' marker we wait for is parsed */
    if (illcmd && row > 0 && strcmp (waitstr, ill) == 0)
    { illcmd = 0; break; }

    /*
     * Rogue throws away its typeahead when we hit a trap or teleport,
     * and the ';' that makes it answer goes with it.  If Rogue falls
     * silent while we still wait for that answer, and is itself
     * waiting for a key, ask again.  Asking when Rogue is merely slow
     * would get a second answer and put us a reply out of step.
     */
    if (!replaying && resent < 1000 && strcmp (waitstr, ill) == 0)
    { fd_set fds;
      struct timeval tv;
      int ready;

      FD_ZERO (&fds); FD_SET (fileno (frogue), &fds);
      tv.tv_sec = 0; tv.tv_usec = 20000;
      ready = select (fileno (frogue) + 1, &fds, NULL, NULL, &tv);
      if (ready < 0 && errno == EINTR) continue;	/* A signal: look again */
      if (ready == 0)
      { /*
         * What we send reaches Rogue by way of a kernel worker, and on
         * a busy machine that can take longer than our wait, with Rogue
         * still asleep at its read.  A ';' sent then gets an answer of
         * its own, and we are a reply out of step from there on.  So
         * ask again only when Rogue has been waiting for ten looks.
         */
        if (!roguewaiting ()) quiet = 0;
        else if (++quiet >= 10 || (version == RV55A && pcmorewaits ()))
        { char *mp;

          quiet = 0; resent++;

          /*
           * PC Rogue's " More " is not sent again when the next message
           * ends where the last one did ("You swing and hit the hobgoblin",
           * "You have defeated the hobgoblin"): it is on our screen still,
           * and Rogue waits for a space, which is all it takes there.
           */
          if (version == RV55A &&
              ((mp = strstr (screen[0], " More ")) != NULL ||
               (mp = strstr (screen[0], " Cont ")) != NULL))
          { char was[7];

            memcpy (was, mp, 6); was[6] = '\0';
            for (i = mp - screen[0]; i < 80; i++) screen[0][i] = ' ';
            if (!terped) { terpmes (); terped = 1; }
            memcpy (mp, was, 6);
            sendnow (onat == 2 ? " ;" : " ");
            aftermore = 1; newmsg = 0; pend = 0;
            if (onat == 2) { s = waitstr; illcmd = 0; }
          }
          else
            sendnow (";");
        }
        continue;
      }
      quiet = 0;
    }

    /*
     * Starting a game, a message can wait at a " More " before our "v;"
     * is read (PC Rogue, with a monster beside us from the first turn,
     * a medusa's gaze): Rogue throws away every key but a space while
     * it waits, our "v;" with them, and we waited for the version for
     * good.  Once Rogue has waited ten looks with the prompt on top,
     * answer it and ask again.
     */
    if (!replaying && resent < 20 && strcmp (waitstr, "ersion ") == 0)
    { fd_set fds;
      struct timeval tv;
      int ready;

      FD_ZERO (&fds); FD_SET (fileno (frogue), &fds);
      tv.tv_sec = 0; tv.tv_usec = 20000;
      ready = select (fileno (frogue) + 1, &fds, NULL, NULL, &tv);
      if (ready < 0 && errno == EINTR) continue;	/* A signal: look again */
      if (ready == 0)
      { if (!roguewaiting ()) quiet = 0;
        else if (++quiet >= 10 && strstr (screen[0], "More") != NULL)
        { quiet = 0; resent++;
          sendnow (" v;");
        }
        continue;
      }
      quiet = 0;
    }

    ch = getroguetoken ();

    /* If message ends in "(* for list): ", call terpmes */
    if (ch == *q)
    { if (*++q == 0 && !terped)
      { waited = 0; terpmes (); terped = 1;
        /*
         * PC Rogue's prompt ends at its ':'.  If our reply read on (as
         * dropreply does past "Range is"), that ':' is on our screen
         * where it belongs, and the cursor is elsewhere: leave it be.
         */
        if (version == RV55A && waited) continue;
      }
    }
    else q = (version == RV55A) ? "(* for list):" : "(* for list): ";

    /* Rogomatic now keys off of the grass under the Tombstone to  */
    /* detect that it has been killed. This was done because the   */
    /* "Press return" prompt only happens if there is a score file */
    /* Available on that system. Hopefully the grass is the same   */
    /* in all versions of Rogue!                                   */
    if (ch == *d) { if (0 == *++d) { addch (ch); deadrogue (); return;} }
    else d = grass;

    /*
     * PC Rogue says "--More--" as well, under a window it puts up (as of
     * magic detection): watch for both, and take this one by its length.
     */
    if (version == RV55A)
    { if (ch == *m2)
      { if (*++m2 == 0)
        { m2 = "More--"; m = ""; moretxt = "--More--"; morelen = 8;
          pcwindow = 1;			/* what follows is the window */
        }
      }
      /* A window's "--More--" comes all in one piece: a cursor move
         between "More" and a wall's "--" is no window (and froze our map) */
      else m2 = "More--";
      /* and " Cont " in the middle of a message longer than the screen */
      if (ch == *m3)
      { if (*++m3 == 0)
        { m3 = " Cont "; m = ""; moretxt = " Cont "; morelen = 6; }
      }
      else if (ch >= ' ') m3 = " Cont ";
    }

    /* If the message has a more, strip it off and call terpmes */
    if (*m == 0 || ch == *m)
    { if (*m == 0 || *++m == 0)
      { /* The last 50 messages before we give up ==> start logging */
        if (++morecount > 29950 && !logging) 
	{ toggleecho (); dwait (D_WARNING, "Started logging --More-- loop."); }

        /*
         * Far more messages than any one command produces ==> infinite
         * loop.  Being held or asleep with monsters attacking gives a
         * few hundred, and a floating eye can keep us transfixed until
         * we starve.  That is a few thousand turns, twice as many with
         * a ring of slow digestion, and two monsters hitting us all
         * the while give two messages a turn, so the limit is above that.
         */
        if (morecount > 30000) dwait (D_FATAL, "Caught in --More-- loop.");

	/*
	 * Send a space (and possibly a semicolon) to clear the message.
	 * But if Rogue asked which hand a ring goes on, when we thought
	 * one hand was taken, a ';' is no answer and another would go
	 * round for ever: say left, and take inventory afresh.
	 */
        /* PC Rogue's " More " is in standout; its end comes after */
        if (version == RV55A) { revvideo = 0; standend (); }

        if ((stlmatch (screen[0], "L or R") ||
             (version == RV55A && stlmatch (screen[0], "Please type L or R"))) &&
            !replaying)
        { sendnow (onat == 2 ? " l;" : " l");
          usesynch = 0;
        }
        /*
         * Nor is it one when Rogue wants the letter of an item, for a
         * command we did not mean to give: it asks again after every
         * wrong letter.  An escape gets us out of that.
         */
        /* PC Rogue's identify will not be refused: give it a letter */
        else if (version == RV55A &&
                 stlmatch (screen[0], "You must identify something") &&
                 !replaying)
        { sendnow (onat == 2 ? " a;" : " a");
          usesynch = 0;
        }
        else if ((stlmatch (screen[0], "Please specify a letter") ||
                  (version == RV55A && stlmatch (screen[0], "Range is"))) &&
                 !replaying)
        { sendnow (onat == 2 ? " %c;" : " %c", ESC);
          usesynch = 0;
        }
        else if (onat == 2) sendnow (" ;");
        else                sendnow (" ");

        /* Clear the --More-- of the end of the message */
        for (i = max (col - (morelen - 1), 0); i < col && i < 80; screen[0][i++] = ' ');
        /* PC Rogue's " More " ends its line, but the clear of what an
           older, longer message left after it comes after: clear it now */
        if (version == RV55A)
          for (i = max (col, 0); i < 80; screen[0][i++] = ' ');
        col++;		/* Else position is off for {do}/{bs} */

        if (!terped && !againlen)	/* Interpret the message */
        { terpmes (); terped = 1; }
        newmsg = 0; pend = 0; againlen = 0;

        /*
         * The --More-- is still on Rogue's screen, and what Rogue
         * writes next takes it to be: a letter of the next message
         * that is already there is not sent again.  Put it back.
         */
        if (col >= morelen && col <= 80) memcpy (&screen[0][col - morelen], moretxt, morelen);

        /*
         * The ';' we sent with the space gets an 'Illegal command' of
         * its own.  If the one that ends the reply had come already,
         * and this message after it, that is the one to wait for now.
         */
        if (onat == 2) { s = waitstr; illcmd = 0; }

        aftermore = 1;
        m = morefsm;
        moretxt = (version == RV55A) ? " More " : "--More--";
        morelen = strlen (moretxt);
        continue;			/* Keep terped for next token */
        /* This code gets rid of the "Studded leather arm" bug */
	/* But it causes other problems.		MLM   */
        /* sprintf (&screen[0][col - 7], "--More--"); */ 
      }
    }
    else if (ch >= ' ') m = morefsm;

    /* If the message is 'Call it:', cancel the request */
    if (ch == *call)
    { if (*++call == 0)
      { /* Send an escape (and possibly a semicolon) to clear the message */
        if (onat == 2) sendnow ("%c;", ESC);
        else           sendnow ("%c", ESC);
      }
    }
    else call = callfsm;

    /* Check to see whether we have read the synchronization string */
    if (*s) { if (ch == *s) s++; else s = waitstr; }

    /* Now figure out what the token means */
    switch (ch)
    { case BS_TOK: 
        col--;
        break;

      case CE_TOK:
        if (row == 0 && pend && col < msgend ())
        { terpmes (); terped = 1; newmsg = 0; pend = 0; }
        if (row == 0 && col == 0 && screen[0][0] == 'T' && !terped)
        { terpmes (); terped = 1; }
        if (row > 0 && row < 23)
          for (i = max (col, 0); i < 80; i++)
          { if (!pcwindow) updatepos (' ', row, i);
            screen[row][i] = ' ';
          }
        else if (row == 0 || row == 23)
          for (i = max (col, 0); i < 80; i++)
            screen[row][i] = ' ';

        /*
         * A --More-- means another message is coming.  When it is the
         * same as the one before, "Some food. (a)" twice, Rogue sends
         * none of its letters, only the cursor to its end and a clear
         * of the --More--.  It is a message all the same: a second
         * thing picked up, a second blow.
         */
        /* (Not PC Rogue's: answered, its " More " puts back the blanks
           it covered, which curses sends as this clear) */
        if (row == 0 && aftermore && !newmsg && col > 0 && !terped &&
            version != RV55A)
        { terpmes (); terped = 1; againlen = col; }	/* Not twice, if a */
        if (row == 0) aftermore = 0;			/* --More-- follows */

        if (row) { at (row, col); clrtoeol (); }
        else if (col == 0) screen00 = ' ';
        break;

      case CL_TOK: 
        pcwindow = 0;
        if (!terped && newmsg)
        { terpmes (); terped = 1; newmsg = 0; pend = 0; }
        clearscreen ();
        break;

      case CM_TOK: 
        screen00 = screen[0][0];
        /*
         * A message is complete once the cursor leaves the message
         * line, but Rogue draws the map after writing it, and messages
         * such as picking something up must be read with the map, and
         * our position, up to date.  So leave it pending until Rogue
         * starts to overwrite it.  Only the 'Illegal command' that
         * ends Rogue's reply is taken as soon as the cursor leaves.
         */
        if (!terped && newmsg && lastrow == 0 && row != 0)
        { if (stlmatch (screen[0], "Illegal command"))
          { terpmes (); terped = 1; newmsg = 0; pend = 0; }
          else pend = 1;
        }
        lastrow = row;
        break;

      case CR_TOK: 
        /* Move first: terpmes may answer a prompt and read more output */
        col = 0;
        if (row == 0 && !terped && newmsg)
        { terpmes (); terped = 1; newmsg = 0; pend = 0; }
        break;

      case DO_TOK:
        if (row == 0 && !terped && newmsg)
        { terpmes (); terped = 1; newmsg = 0; pend = 0; }
        row++;
        break;

      case ER_TOK: 
        break;

      case LF_TOK:
        row++;
        /* PC Rogue's terminal is raw, and its curses moves straight down
           with a line feed: the column stays as it was */
        if (version != RV55A) col = 0;
        break;

      case ND_TOK:
        col++;
        break;

      case SE_TOK: 
        revvideo = 0;
	standend ();
        break;

      case SO_TOK: 
        revvideo = 1;
	standout ();
        break;

      case TA_TOK: 
        col = 8 * (1 + col / 8);
        break;

      case EOF:
	if (interrupted) return;
        if (!replaying || !logdigested) { playing = 0; return; }
	saynow ("End of game log, type 'Q' to exit.");
        return;
        break;

      case UP_TOK:
        row--;
        lastrow = row;
        break;

      default: 
        /* Off the screen, where only a damaged log can put us */
        if (row < 0 || row > 23 || col < 0 || col > 79)
        { col++; break; }

        if (ch < ' ')
        { saynow ("Unknown character '\\%o'--more--", ch);
          waitforspace (); 
        }
        else if (row) 
        { at (row, col);
          if (!emacs && !terse) addch (ch);
          if (row == 23) botprinted = 1;
          else if (!pcwindow) updatepos (ch, row, col);
        }
        else if (col == 0)
        { screen00 = screen[0][0]; }
        if (row == 0 && pend && col < msgend ())
        { terpmes (); terped = 1; newmsg = 0; pend = 0; }

        /* terpmes can read on (waitfor), and leave us anywhere */
        if (row < 0 || row > 23 || col < 0 || col > 79)
        { col++; break; }

        /* Only text that changes the message line makes a new message, */
        /* and PC Rogue's repeat count, redrawn at each step, is no text */
        if (row == 0 && screen[0][col] != ch && !(version == RV55A && col >= 75))
        { newmsg = 1; aftermore = 0; }
        if (row == 0 && col < againlen) againlen = 0;	/* Another message */
        screen[row][col++] = ch;
        break;
    }

    terped = 0;
  }

  if (botprinted) terpbot ();

  if (atrow != atrow0 || atcol != atcol0) 
  { updateat ();	/* Changed position, record the move */
    moved = 1;		/* Indicate that we moved */
    wakemonster (8);	/* Wake up adjacent mean monsters */
    currentrectangle();	/* Keep current rectangle up to date.   LGCH */
  }

  if (!usesynch && !pending ()) 
  { usesynch = 1;
    lastobj = NONE;
    resetinv();
  }

  /* Rogue 3.4 says only that 'z' is not in the pack, not what is */
  if (version == RV34A) checkrange = 0;

  if (version < RV53A && checkrange && !pending ())
  { command (T_OTHER, "Iz"); checkrange = 0; }
 
  /* If mapping status has changed */
  if (didreadmap && wasmapped != didreadmap)
  { dwait (D_CONTROL | D_SEARCH, "wasmapped: %d   didreadmap: %d",
           wasmapped, didreadmap);

    mapinfer ();
  }

  if (didreadmap != Level)
  { doors = doorlist;
    while (doors != newdoors)
    { r = *doors++; c = *doors++;
      dwait (D_INFORM, "new door at %d, %d", r, c);
      inferhall (r, c);
    }
  }

  if (!blinded)
    for (i = atrow-1; i <= atrow+1; i++)         /* For blanks around the  */
      for (j = atcol-1; j <= atcol+1; j++)       /* rogue...               */
	if (seerc(' ',i,j) && onrc(CANGO,i,j))   /* CANGO+BLANK impossible */
	{ unsetrc (CANGO | SAFE, i, j);          /* Infer cant go and...   */
	  setnewgoal ();		         /* invalidate the map.    */
	}

  /* Avoid endless moves when in corridor area and blinded. */
  /* If the move did not succeed, assume that we can't go there. */
  /* Groping steps out and back again in one command: that ends  */
  /* where it began, and the square it stepped onto is no wall.  */
  if (blinded && !confused && !moved && !didfight && movedir != NOTAMOVE &&
      commandarg (lastcmd, 1) == '\0')
  {
    r = atdrow(movedir);
    c = atdcol(movedir);
    if (onrc(CANGO, r, c))
    {
      unsetrc (CANGO | SAFE, r, c);	/* Infer cant go and...   */
      setnewgoal ();			/* invalidate the map.    */
    }
  }

  at (row, col); 
  if (!emacs && !terse) refresh ();
}

/*
 * pcmorewaits: PC Rogue waits at " More " (or " Cont ") with the cursor
 * just after it: the cursor move is the last of its refresh.  At the end
 * of the line the cursor has gone on to the start of the next.
 */

int pcmorewaits ()
{ if (row == 0 && col >= 6 && col <= 80 &&
      (strncmp (&screen[0][col - 6], " More ", 6) == 0 ||
       strncmp (&screen[0][col - 6], " Cont ", 6) == 0))
    return (1);
  if (row == 1 && col == 0 &&
      (strncmp (&screen[0][74], " More ", 6) == 0 ||
       strncmp (&screen[0][74], " Cont ", 6) == 0))
    return (1);
  return (0);
}

/*
 * terpbot: Read the Rogue status line and set the various status
 * variables. This routine depends on the value of version to decide what
 * the status line looks like.
 */

terpbot ()
{ char sstr[30], modeline[256];
  int oldlev = Level, oldgold = Gold, oldhp = Hp, Str18 = 0;
  extern int geneid;
  register int i, oldstr = Str, oldAc = Ac, oldExp = Explev;

  sstr[0] = '\0';			/* In case Str: is not read */

  /* Since we use scanf to read this field, it must not be left blank */
  if (screen[23][78] == ' ') screen[23][78] = 'X';

  /* Read the bottom line, there are three versions of the status line */
  if (version < RV52A)		/* Rogue 3.4, 3.6 and 4.22 */
  { sscanf (screen[23],
            " Level: %d Gold: %d Hp: %d(%d) Str: %29s Ac: %d Exp: %d/%d %29s",
            &Level, &Gold, &Hp, &Hpmax, sstr, &Ac, &Explev, &Exp, Ms);
    sscanf (sstr, "%d/%d", &Str, &Str18);
    Str = Str * 100 + Str18;
    if (Str > Strmax) Strmax = Str;
    if (version < RV36A && hunger34) { Ms[0] = hunger34; Ms[1] = '\0'; }
  }
  else if (version < RV53A)	/* Rogue 5.2 (versions A and B) */
  { sscanf (screen[23],
         " Level: %d Gold: %d Hp: %d(%d) Str: %d(%d) Ac: %d Exp: %d/%d %29s",
         &Level, &Gold, &Hp, &Hpmax, &Str, &Strmax, &Ac, &Explev, &Exp, Ms);

    Str = Str * 100; Strmax = Strmax * 100;
  }
  else if (version == RV55A)	/* PC Rogue 1.48: a title, not Exp */
  { static char *title[] = { "Guild Novice", "Apprentice", "Journeyman",
      "Adventurer", "Fighter", "Warrior", "Rogue", "Champion",
      "Master Rogue", "Warlord", "Hero", "Guild Master", "Dragonlord",
      "Wizard", "Rogue Geek", "Rogue Addict", "Schmendrick", "Gunfighter",
      "Time Waster", "Bug Chaser", NULL };
    char ttl[14];

    char *f;
    int v, w, armored;

    /*
     * Read each field that is there.  After a new level PC Rogue draws
     * "Level:" alone, and each other field only when it next changes:
     * keep what we knew of the rest until then.
     */
    if ((f = strstr (screen[23], "Level:")) != NULL) sscanf (f, "Level:%d", &Level);
    if ((f = strstr (screen[23], "Hits:")) != NULL &&
        sscanf (f, "Hits:%d(%d)", &v, &w) == 2) { Hp = v; Hpmax = w; }
    if ((f = strstr (screen[23], "Str:")) != NULL &&
        sscanf (f, "Str:%d(%d)", &v, &w) == 2) { Str = v * 100; Strmax = w * 100; }
    if ((f = strstr (screen[23], "Gold:")) != NULL) sscanf (f, "Gold:%d", &Gold);
    armored = (f = strstr (screen[23], "Armor:")) != NULL &&
              sscanf (f, "Armor:%d", &v) == 1;
    if (armored) Ac = 11 - v;

    /* The title of experience level n is at column 60 (none for 1) */
    memcpy (ttl, &screen[23][60], 13); ttl[13] = '\0';
    for (i = 12; i >= 0 && ttl[i] == ' '; i--) ttl[i] = '\0';
    for (i = 0; title[i] != NULL; i++)
      if (strcmp (ttl, title[i]) == 0) { Explev = i + 2; break; }
    if (title[i] == NULL && !*ttl && armored) Explev = 1;	/* A whole line */
    Exp = 0;

    /* Hungry, Weak or Faint at column 73 (or our X at 78) */
    Ms[0] = '\0'; sscanf (&screen[23][73], "%29s", Ms);
  }
  else				/* Rogue 5.3 (and beyond???) */
  { sscanf (screen[23],
         " Level: %d Gold: %d Hp: %d(%d) Str: %d(%d) Arm: %d Exp: %d/%d %29s",
         &Level, &Gold, &Hp, &Hpmax, &Str, &Strmax, &Ac, &Explev, &Exp, Ms);

    Str = Str * 100; Strmax = Strmax * 100; Ac = 10 - Ac;
  }

  /*
   * Note for rgmloop when our maximum hit points reach 127, the most a
   * char holds, and if they ever go below zero: a Rogue that keeps them
   * in a char and does not cap them wraps there, and the hero dies at
   * the next blow.  rgmloop keeps such a game as "hpmax".
   */
  { static int hpnoted = 0;
    int note = Hpmax < 0 ? 2 : Hpmax >= 127 ? 1 : 0;

    if (note > hpnoted)
    { FILE *f = fopen ("hpmax.dbg", "a");
      if (f != NULL)
      { fprintf (f, "turns %d level %d Hp %d(%d) Explev %d\n",
                 turns, Level, Hp, Hpmax, Explev);
        fclose (f);
      }
      hpnoted = note;
    }
  }

  armorfromac ();			/* Rogue 3.4: the modifier of our armor */

  /* Monitor changes in some variables */
  if (screen[23][78] == 'X') screen[23][78] = ' ';	/* Restore blank */
  if (oldlev != Level)       { levelnote (); newlevel (); }
  if (Level > MaxLevel)      MaxLevel = Level;
  if (oldgold < Gold)        deletestuff (atrow, atcol);
  if (oldhp < Hp)            newring = 1;

  lastdamage = max (0, oldhp - Hp);
  
  /* 
   * Insert code here to monitor changes in attributes due to special
   * attacks					MLM October 26, 1983.
   */
  
  setbonuses ();

  /* 
   * If in special output modes, generate output line
   */
  
  if ((oldlev != Level || oldgold != Gold || oldstr != Str ||
       oldAc != Ac || oldExp != Explev))
  {
    /* Stuff the new values into the argument space (for ps command) */
    sprintf (modeline, "Rgm %d: Id%d L%d %d %d(%d) s%d a%d e%d    ",
             rogpid, geneid, Level, Gold, Hp, Hpmax, Str / 100, 10-Ac, Explev);
    if (arglen > 0)			/* No more than both will hold */
    { modeline[min (arglen, (int) sizeof (modeline)) - 1] = '\0';
      strcpy (parmstr, modeline); }

    /* Handle Emacs and Terse mode */
    if (emacs || terse)
    { /* Skip backward over blanks and nulls */
      for (i = 79; screen[23][i] == ' ' || screen[23][i] == '\0'; i--);
      screen[23][++i] = '\0';

      if (emacs)
      { sprintf (modeline, " %s (%%b)", screen[23]);
        if (strlen (modeline) > 72) sprintf (modeline, " %s", screen[23]);
        fprintf (realstdout, "%s", modeline);
        fflush (realstdout);
      }
      else if (terse && oldlev != Level)
      { fprintf (realstdout, "%s\n", screen[23]);
        fflush (realstdout);
      }
    }
  }
}

/*
 * dumpwalls: Dump the current screen map
 */

dumpwalls ()
{ register int   r, c, S;
  char ch;

  printexplored ();

  for (r = 1; r < 23; r++)
  { for (c = 0; c < 80; c++)
    { S=scrmap[r][c];
      ch = (ARROW&S)                   ? 'a' :
           (TELTRAP&S)                 ? 't' :
           (TRAPDOR&S)                 ? 'v' :
           (GASTRAP&S)                 ? 'g' :
           (BEARTRP&S)                 ? 'b' :
           (DARTRAP&S)                 ? 's' :
           (WATERAP&S)                 ? 'w' :
           (TRAP&S)                    ? '^' :
           (STAIRS&S)                  ? '>' :
           (RUNOK&S)                   ? '%' :
           ((DOOR+BEEN&S)==DOOR+BEEN)  ? 'D' :
           (DOOR&S)                    ? 'd' :
           ((BOUNDARY+BEEN&S)==BOUNDARY+BEEN) ? 'B' :
           ((ROOM+BEEN&S)==ROOM+BEEN)  ? 'R' :
           (BEEN&S)                    ? ':' :
           (HALL&S)                    ? '#' :
           ((BOUNDARY+WALL&S)==BOUNDARY+WALL) ? 'W' :
           (BOUNDARY&S)                ? 'b' :
           (ROOM&S)                    ? 'r' :
           (CANGO&S)                   ? '.' :
           (WALL&S)                    ? 'W' :
           (S)                         ? 'X' : '\0';
      if (ch) mvaddch (r, c, ch);
    }
  }

  at (row, col);
}

/*
 * sendnow: Send a string to the Rogue process.
 */

/* VARARGS1 */
sendnow (char *f, ...)
{ char cmd[128];
  register char *s = cmd;
  va_list ap;
  
  va_start (ap, f);
  vsprintf (cmd, f, ap);
  va_end (ap);

  while (*s) sendcnow (*s++);
}

/*
 * sendcnow: send a character to the Rogue process. This routine also does
 * the logging of characters in echo mode.
 */

sendcnow (c)
int c;
{ if (replaying) return;
  if (logging)
  { if (cecho)
      { fprintf (fecho, "\nC: \"%c", c); cecho = !cecho; }
    else
      fprintf (fecho, "%c", c);
  }
  fprintf (trogue, "%c", c);
}

/*
 * send: add a string to the queue of commands to be sent to Rogue. The
 * commands are sent one at a time by the resend routine.
 */

# define bump(p,sizeq) (p)=((p)+1)%sizeq

/* VARARGS1 */
send (char *f, ...)
{ char cmd[128];
  register char *s = cmd;
  va_list ap;

  va_start (ap, f);
  vsprintf (s, f, ap);
  va_end (ap);

  for (; *s; bump (tail, SENDQ))
    queue[tail] = *(s++);

  /* Appends null, so resend will treat as a unit */
  queue[tail] = '\0';
  bump (tail, SENDQ);
}

/*
 * resend: Send next block of characters from the queue
 */

resend ()
{ register char *l=lastcmd;		/* Ptr into last command */

  morecount = 0;			/* Clear message count */
  if (head == tail) return (0);		/* Fail if no commands */

  /* Send all queued characters until the next queued NULL */
  while (queue[head])
  { if (l < lastcmd + 63) *l++ = queue[head];	/* lastcmd[64] */
    sendcnow (queue[head]); bump (head, SENDQ);
  }
  bump (head, SENDQ);
  *l = '\0';

  return (1);				/* Return success */
}

/*
 * pending: Return true if there is a command in the queue to be sent to
 * Rogue.
 */

pending ()
{ return (head != tail);
} 

/*
 * getroguetoken: get a command from Rogue (either a character or a
 * cursor motion sequence).
 */

/*
 * getroguechar: read one character from Rogue.  A signal that arrives
 * while we wait, such as the one for a change of window size, makes
 * the read fail; that is not the end of the game, so read again.
 */

int getroguechar ()
{ int ch;

  while ((ch = fgetc (frogue)) == EOF && ferror (frogue) && errno == EINTR)
    clearerr (frogue);
  return (ch);
}

int getroguetoken ()
{ int ch;
  int getlogtoken();

  if (replaying)
    return (getlogtoken());

  ch = GETROGUECHAR;

  /* Convert escape sequences into tokens (negative numbers) */
  if (ch == ESC)
  { switch (ch = GETROGUECHAR)

    { case CE_CHR: ch = CE_TOK; break;
      case CL_CHR: ch = CL_TOK; break;
      case CM_CHR: ch = CM_TOK; break;
      case DO_CHR: ch = DO_TOK; break;
      case ND_CHR: ch = ND_TOK; break;
      case SE_CHR: ch = SE_TOK; break;
      case SO_CHR: ch = SO_TOK; break;
      case UP_CHR: ch = UP_TOK; break;
      default: saynow ("Unknown sequence ESC-%s --More--", unctrl(ch));
               waitforspace ();
               ch = ER_TOK;
    }
  }

  /* Get arguments for cursor addressing */
  if ((int) ch == CM_TOK)
  { row = (int) GETROGUECHAR - 32; col = (int) GETROGUECHAR - 32; }

  /* Log the tokens (but not end of file, getrogue must see that) */
  if (logging && ch != EOF)
  { if (!cecho) { fprintf (fecho, "\"\nR: "); cecho = !cecho; }
    if (ISPRT (ch)) fprintf (fecho, "%c", ch);
    else switch (ch)
    { case BS_TOK: fprintf (fecho, "{bs}");                   break;
      case CE_TOK: fprintf (fecho, "{ce}");                   break;
      case CL_TOK: fprintf (fecho, "{ff}");                   break;
      case CM_TOK: fprintf (fecho, "{cm(%d,%d)}", row, col);  break;
      case CR_TOK: fprintf (fecho, "{cr}");                   break;
      case DO_TOK: fprintf (fecho, "{do}");                   break;
      case LF_TOK: fprintf (fecho, "{nl}");                   break;
      case ND_TOK: fprintf (fecho, "{nd}");                   break;
      case SE_TOK: fprintf (fecho, "{se}");                   break;
      case SO_TOK: fprintf (fecho, "{so}");                   break;
      case TA_TOK: fprintf (fecho, "{ta}");                   break;
      case UP_TOK: fprintf (fecho, "{up}");                   break;
      case ER_TOK: fprintf (fecho, "{ERRESC}", ch);           break;
      default:     fprintf (fecho, "{ERR%o}", ch);
                   ch = ER_TOK;
    }
    fflush (fecho);
  }
  
  return (ch);
}

/*
 * at: move the cursor. Now just a call to move();
 */

at (r, c)
int   r, c;
{ move (r, c);
}

/*
 * deadrogue: Called when we have been killed, it reads the tombstone
 * to see how much we had when we died and who killed us. It then
 * calls quitrogue to handle the termination handshaking and log the
 * game.
 */

# define GOLDROW 15
# define KILLROW 17
# define TOMBCOL 19

deadrogue ()
{ int    mh;
  char  *killer, *killend;

  printw ("\n\nOops...");
  refresh ();

  if (version == RV54A)		/* Rogue 5.4 centres them higher up */
  { static char kbuf[81];

    for (mh = 0; mh < 80 && !isdigit (screen[7][mh]); mh++) ;
    if (mh < 80) sscanf (&screen[7][mh], "%d", &Gold);

    strncpy (kbuf, screen[9], 80);
    killer = kbuf;
    killend = killer+79;
    while (*killer==' ' || *killer=='|') ++killer;
    while (killend >= killer && (*killend==' ' || *killend=='|'))
      *(killend--) = '\0';
  }
  else if (version == RV55A)	/* PC Rogue: in a box, "N Au", "a <killer>" */
  { static char kbuf[81];

    for (mh = 0; mh < 80 && !isdigit (screen[18][mh]); mh++) ;
    if (mh < 80) sscanf (&screen[18][mh], "%d", &Gold);

    strncpy (kbuf, screen[16], 80); kbuf[80] = '\0';
    killer = kbuf;
    killend = killer+79;
    while (*killer==' ' || *killer=='|') ++killer;
    while (killend >= killer && (*killend==' ' || *killend=='|' || !*killend))
      *(killend--) = '\0';
    if (stlmatch (killer, "a ")) killer += 2;
    else if (stlmatch (killer, "an ")) killer += 3;
  }
  else
  { sscanf (&screen[GOLDROW][TOMBCOL], "%18d", &Gold);

    killer = &screen[KILLROW][TOMBCOL];
    killend = killer+17;
    while (*killer==' ') ++killer;
    while (*killend==' ') *(killend--) = '\0';
  }

  /* Record the death blow if killed by a monster */
  if ((mh = findmonster (killer)) != NONE)
  { addprob (&monhist[mh].theyhit, SUCCESS);
    addstat (&monhist[mh].damage, Hp);
  }

  quitrogue (killer, Gold, DIED);
}

/*
 * quitrogue: we are going to quit. Log the game and send a \n to 
 * the Rogue process, then wait for it to die before returning.
 */

quitrogue (reason, gld, terminationtype)
char *reason;                   /* A reason string for the summary line */
int gld;                       /* What is the final score */
int terminationtype;            /* SAVED, FINSISHED, or DIED */
{ struct tm *localtime(), *ts;
  long clock;
  char  *k, *r;
  
  /* Save the killer and score */
  for (k=ourkiller, r=reason; *r && *r != ' ' && k < ourkiller+63; ++k, ++r)
    *k = *r;					/* ourkiller[64] */
  *k = '\0';
  ourscore = gld;

  /* Dont need to make up any more commands */
  if (!replaying || !logdigested)
    playing = 0;

  /* Now get the current time, so we can date the score */    
  clock = time(&clock);
  ts = localtime(&clock);

  /* Build a summary line */  
  sprintf (sumline, "%3s %2d, %4d %-8.8s %7d%s%-17.17s %3d %3d ",
           month[ts -> tm_mon], ts -> tm_mday, 1900 + ts -> tm_year,
           getname (), gld, cheat ? "*" : " ", reason, MaxLevel, Hpmax);
  
  /* Added to, never past sumline[128] (sprintf onto itself had no bound) */
  if (Str % 100)
    appendf (sumline, 128, "%2d.%2d", Str/100, Str%100);
  else
    appendf (sumline, 128, "  %2d ", Str/100);

  appendf (sumline, 128, " %2d %2d/%-6d  %d",
           Ac, Explev, Exp, ltm.gamecnt);

  /* Now write the summary line to the log file */
  at (23, 0); clrtoeol (); refresh ();

  /* 22 is index of score in sumline */
  if (!replaying)
    add_score (sumline, versionstr, (terse || emacs || noterm));

  /* Restore interrupt status */
  reset_int ();

  /* Set the termination message based on the termination method */
  if (stlmatch (reason, "total winner"))
    termination = "victorius";
  else if (stlmatch (reason, "user typing quit"))
    termination = "abortivus";
  else if (stlmatch (reason, "gave up"))
    termination = "inops consilii";
  else if (stlmatch (reason, "quit (scoreboard)"))
    termination = "callidus";
  else if (stlmatch (reason, "saved"))
    termination = "suspendus";

  /* Rogue may have exited already, dont die writing to it */
  signal (SIGPIPE, SIG_IGN);

  /* Send the requisite handshaking to Rogue */
  /*
   * Our terminal's down arrow is a line feed, and PC Rogue reads its keys
   * through curses' keypad: there Enter must be a carriage return.
   */
  if (terminationtype == DIED)
    if (version == RV54A)
      sendnow ("\n\n");
    else if (version == RV55A)
      sendnow ("\r");
    else
      sendnow ("\n");
  else if (terminationtype == FINISHED)
    sendnow (version == RV55A ? "Qy\r" : "Qy\n");
  else
  {
    sendnow ("Syy"); /* Must send two yesses,  R5.2 MLM */
    /* If fatal error, kill rogue process, as it wont do a save */
    if (stlmatch (reason, "fatal error trap"))
    {
      critical ();
      if (rogpid > 0) kill (rogpid, SIGHUP);
      uncritical ();
    }
  }

  /*
   * Wait for Rogue to die.  Rogue 5.4 throws away what was typed ahead
   * before it asks "[Hit any key to quit, 'r' to replay]", and our key
   * can come too soon, while it writes the scores: Rogue then waits for
   * a key and we for Rogue.  So say it again each second until it goes.
   */
  if ((version == RV54A || version == RV55A) && terminationtype != SAVED &&
      rogpid > 0)
  { int i;
    for (i = 1; i <= 600 && waitpid (rogpid, (int *) NULL, WNOHANG) == 0; i++)
    { usleep (100000);
      /* (PC Rogue flushes what it was sent before it asks, once) */
      if (i % (version == RV55A ? 1 : 10) == 0)
        sendnow (version == RV55A ? "\r" : "\n");
    }
  }
  else
    wait ((int *) NULL);
  rogpid = 0;				/* Its number may now be another's */
}

/*
 * waitfor: snarf characters from Rogue until a string is found.
 *          The characters are echoed to the users screen.
 *
 *          The string must not contain a valid prefix of itself
 *          internally.                         
 *
 * MLM 8/27/82
 */

waitfor (mess)
char *mess;
{ register char *m = mess;
  register int ch, i;

  waited = 1;
  while (*m)
  { ch = getroguetoken ();

    if (ch == EOF) return;		/* Rogue is gone, stop waiting */

    if (ch == *m) m++;
    else m = mess;

    /*
     * Keep the cursor and our copy of the message line in step with
     * what Rogue sent, so that getrogue can carry on from here.  Rogue
     * only sends the characters that changed, so text skipped without
     * being recorded would be missing from the next message.
     */
    switch (ch)
    { case BS_TOK: col--; break;
      case CR_TOK: col = 0; break;
      case LF_TOK: row++; if (version != RV55A) col = 0; break;	/* As in getrogue */
      case DO_TOK: row++; break;
      case UP_TOK: row--; break;
      case ND_TOK: col++; break;
      case TA_TOK: col = 8 * (1 + col / 8); break;
      /* PC Rogue: a monster drawn in standout is one detected, not seen */
      case SO_TOK: if (version == RV55A) { revvideo = 1; standout (); } break;
      case SE_TOK: if (version == RV55A) { revvideo = 0; standend (); } break;
      case CE_TOK: if (row == 0)
		     for (i = max (col, 0); i < 80; i++) screen[0][i] = ' ';
		   /* PC Rogue: and the map, as getrogue would */
		   else if (version == RV55A && row > 0 && row < 24)
		   { for (i = max (col, 0); i < 80; i++)
		     { if (row < 23 && !pcwindow) updatepos (' ', row, i);
		       screen[row][i] = ' ';
		     }
		     at (row, max (col, 0)); clrtoeol ();
		   }
		   break;
      default:     if (ch >= ' ')
		   { if (row == 0 && col >= 0 && col < 80) screen[0][col] = ch;
		     /*
		      * PC Rogue moves monsters and draws the map while we wait
		      * for a prompt: keep those too, or they are left behind
		      */
		     else if (version == RV55A && row > 0 && row < 24 &&
		              col >= 0 && col < 80)
		     { at (row, col);
		       if (!emacs && !terse) addch (ch);
		       if (row < 23 && !pcwindow) updatepos (ch, row, col);
		       screen[row][col] = ch;
		     }
		     col++;
		   }
    }
  }
}

/*
 * say: Display a messsage on the top line. Restore cursor to Rogue.
 */

/* VARARGS1 */
say (char *f, ...)
{ char buf[BUFSIZ], *b;
  va_list ap;

  if (!emacs && !terse)
  { va_start (ap,f);
    vsprintf (buf, f, ap);
    va_end (ap);
    at (0,0);
    for (b=buf; *b; b++) printw ("%s", unctrl (*b));
    clrtoeol ();
    at (row, col);
  }
}

/*
 * saynow: Display a messsage on the top line. Restore cursor to Rogue,
 *         and refresh the screen.
 */

/* VARARGS1 */
saynow (char *f, ...)
{ char buf[BUFSIZ], *b;
  va_list ap;

  if (!emacs && !terse)
  { va_start (ap,f);
    vsprintf (buf, f, ap);
    va_end (ap);
    at (0,0);
    for (b=buf; *b; b++) printw ("%s", unctrl (*b));
    clrtoeol ();
    at (row, col);
    refresh ();
  }
}

/*
 * waitforspace: Wait for the user to type a space.
 * Be sure to interpret a snapshot command, if given.
 */

waitforspace ()
{  char ch;

   refresh (); 

   if (!noterm) 
     while ((ch = getch()) != ' ')
       if (ch == '/') dosnapshot ();

   at (row, col);
}

/*
 * givehelp: Each time a ? is pressed, this routine prints the next
 * help message in a sequence of help messages. Nexthelp is an 
 */

char *nexthelp[] = 
{ "Rgm commands: t=toggle run mode, e=logging, i=inventory, -=status    [?]",
  "Rgm commands: <ret>=singlestep, `=summary, /=snapshot, R=replay      [?]",
  "Rgm commands: m=long term memory display, G=display gene settings    [?]",
  "Rogue cmds: S=Save, Q=Quit, h j k l H J K L b n u y N B U Y f s < >  [?]",
  "Wizard: d=debug, !=show items, @=show monsters, #=show level flags   [?]",
  "Wizard: ~=version, ^=bowrank, %%=armorrank, $=weaponrank, ==ringrank  [?]",
  "Wizard: (=database, )=cycles, +=possible secret doors, :=chicken     [?]",
  "Wizard: [=weapstat, ]=rustproof armor, r=resetinv, &=object count    [?]",
  "Wizard: *=toggle blind, C=toggle cosmic, M=mazedoor, A=attempt, {=flags",
  NULL
};

char **helpline = nexthelp;

givehelp ()
{ 
  if (*helpline == NULL) helpline = nexthelp;
  saynow (*helpline++);
}

/*
 * pauserogue: Wait for the user to type a space and then redraw the
 *             screen. Now uses the stored image and passes it to
 *             curses rather than sending a form feed to Rogue. MLM
 */

pauserogue ()
{ 
  at (23, 0);
  addstr ("--press space to continue--");
  clrtoeol ();
  refresh ();

  waitforspace ();

  redrawscreen ();
}

/*
 * getrogver: Read the output of the Rogue version command
 *            and set version. RV34A = 341 (3.4, no wands),
 *            RV36A = 361 (3.6), RV42A = 422 (4.22) and RV52A =
 *            521 (5.2). A Rogue
 *            that calls itself 3.6 and has no wands is taken
 *            for 3.4 when we send a "//" command to identify
 *            wands.
 *
 * Get version from first 2000 chars of a log file	Feb 9, 1985 - mlm
 */

# define VERMSG	"ersion "

getrogver ()
{ register char *vstr = versionstr, *m = VERMSG;
  register int cnt = 2000, ch;
 
  if (replaying)			/* Look for version string in log */
  { while (cnt-- > 0 && *m)
    { if (fgetc (logfile) == *m) m++; else m = VERMSG;}
  
    if (*m == '\0')			/* Found VERMSG, get version string */
    { while ((ch = fgetc (logfile)) != ' ' && ch != EOF)
        if (vstr < versionstr + 31) *(vstr++) = ch;
      if (vstr > versionstr) --vstr;
      *vstr = '\0';
    }
    else				/* Use default version */
    { sprintf (versionstr, DEFVER); }

    rewind (logfile);			/* Put log file back to start */
  }

  else					/* Execute the version command */
  { sendnow ("v;");
    getrogue ("ersion ", 0);

    /*
     * Never copy more than fits, whatever Rogue sent.  And put what we
     * read here into our copy of the top line, where Rogue has it: it
     * does not send again a letter of the next message that is there
     * already.
     */
    while ((ch = getroguetoken ()) != EOF)
    { if (row == 0 && col >= 0 && col < 80 && ch >= ' ' && ch <= '~')
        screen[0][col++] = ch;
      if (ch == ' ') break;
      if (vstr < versionstr + 31) *(vstr++) = ch;
    }
    if (vstr > versionstr) --vstr;
    *vstr = '\0';
    getrogue (ill, 2);
  }

  if (stlmatch (versionstr, "3.4"))		version = RV34A;
  else if (stlmatch (versionstr, "3.6"))	version = RV36A;
  else if (stlmatch (versionstr, "4.2"))	version = RV42A;
  else if (stlmatch (versionstr, "5.2"))	version = RV52A;
  else if (stlmatch (versionstr, "5.3"))	version = RV53A;
  else if (stlmatch (versionstr, "5.4"))	version = RV54A;
  else if (stlmatch (versionstr, "1.4"))	version = RV55A;	/* "1.48", its last letter cut */
  else saynow ("What a strange version of Rogue! ");

  /*
   * Reading the version, we asked already for the pack, with the version
   * still unknown, and doresetinv counted no slots: for Rogue 5.3 and 5.4
   * we thought we had no food and no pack until the next look at it.
   */
  if (version >= RV53A && version != RV55A) { invcount = MAXINV; countpack (); }
}

/*
 * charsavail: How many characters are there at the terminal? If any
 * characters are found, 'noterm' is reset, since there is obviously
 * a terminal around if the user is typing at us.
 */

charsavail ()
{ int n = 0;			/* FIONREAD stores an int */
  int retc;
  
  if (retc = ioctl (READ, FIONREAD, &n))
  { saynow ("Ioctl returns %d, n=%d.\n", retc, n);
    n=0;
  }

  if (n > 0) noterm = 0;
  return (n);
}

/*
 * redrawscreen: Make the users screen look like the Rogue screen (screen).
 */

redrawscreen ()
{ register int i, j;
  char ch;
  
  clear ();

  for (i = 1; i < 24; i++) for (j = 0; j < 80; j++)
    if ((ch = screen[i][j]) > ' ') mvaddch(i, j, ch);

  at (row, col);

  refresh ();  
}

/*
 * toggleecho: toggle the I/O echo feature. If first time, open the
 * roguelog file.
 */

toggleecho ()
{ if (replaying) return;
  logging = !logging;
  if (logging)
  { if ((fecho = wopen (ROGUELOG, "w")) == NULL)
    { logging = !logging;
      saynow ("can't open %s", ROGUELOG);
    }
    else
    { fprintf (fecho, "Rogomatic Game Log\n\n"); 
      saynow ("Logging to file %s", ROGUELOG);
      cecho = 1;
      if (*versionstr) command (T_OTHER, "v");
    }
  }
  else
  { if (cecho)
      fprintf (fecho, "\n");
    else
      fprintf (fecho, "\"\n");
    fclose (fecho);

    if (playing) saynow ("File %s closed", ROGUELOG);
  }
  if (playing)
  { at (row, col); refresh (); }
}

/*
 * clearsendqueue: Throw away queued Rogue commands.
 */

clearsendqueue ()
{ head = tail;
}

/*
 * startreplay: Open the log file to replay.
 */

startreplay (logf, logfname)
FILE **logf;
char *logfname;
{ if ((*logf = fopen (logfname, "r")) == NULL)
  { fprintf (stderr, "Can't open '%s'.\n", logfname);
    exit(1);
  }
}

/*
 * putn: Put 'n' copies of character 'c' on file 'f'.
 */

putn (c, f, n)
register char c;
register FILE *f;
register int n;
{
  while (n--)
    putc (c, f);
}

/*
 * printsnap: print a snapshot to file f.
 */

printsnap (f)
FILE *f;
{ register int i, j, length;
  struct tm *localtime(), *ts;
  char *statusline();
  long clock;

  /* Now get the current time, so we can date the snapshot */    
  clock = time(&clock);
  ts = localtime(&clock);

  /* Print snapshot timestamp */  
  fprintf (f, "\nSnapshot taken on %s %d, %d at %02d:%02d:%02d:\n\n",
           month[ts -> tm_mon], ts -> tm_mday, 1900 + ts -> tm_year,
           ts -> tm_hour, ts -> tm_min, ts -> tm_sec);

  /* Print the current map */
  putn ('-', f, 79);
  fprintf (f, "\n");
  for (i = 0; i < 24; i++)
  { for (length = 79; length >= 0 && charonscreen(i,length) == ' '; length--);
    for (j=0; j <= length; j++) fprintf (f, "%c", charonscreen(i,j));
    fprintf (f, "\n");
  }
  putn ('-', f, 79);

  /* Print status variables */
  fprintf (f, "\n\n%s\n\n", statusline ());
  
  /* Print the inventory */
  
  dumpinv (f); 
  fprintf (f, "\n");
  putn ('-', f, 79);
  fprintf (f, "\n");
}

/*
 * getlogtoken: routine to retrieve a rogue token from the log file. 
 * This allows us to replay a game with all the diagnostic commands of
 * Rog-O-Matic at our disposal.					LGCH.
 */

int getlogtoken()
{ int acceptline;
  int ch = GETLOGCHAR;
  int ch1, ch2, dig;

  while (ch == NEWLINE)
  { acceptline = 0;
    if ((ch = GETLOGCHAR) == 'R')
      if ((ch = GETLOGCHAR) == ':')
	if ((ch = GETLOGCHAR) == ' ')
	{ ch = GETLOGCHAR;
	  acceptline = 1;
	}
    if (!acceptline)
      while ((int) ch != NEWLINE && (int) ch != EOF)
	ch = GETLOGCHAR;
  }
  
  if (ch == '{')
  { ch1 = GETLOGCHAR;
    ch2 = GETLOGCHAR;
    ch = GETLOGCHAR;   /* Ignore the closing '}' */
    switch (ch1)
    { case 'b': ch = BS_TOK; break;
      case 'c':
	switch (ch2)
	{ case 'e': ch = CE_TOK; break;
	  case 'm':
	    ch = CM_TOK;
	    row = 0;
	    while ((dig = GETLOGCHAR) != ',' && dig != EOF)
	    { row = row * 10 + dig - '0';
	    }
	    col = 0;
	    while ((dig = GETLOGCHAR) != ')' && dig != EOF)
	    { col = col * 10 + dig - '0'; }
	    GETLOGCHAR;		/* Ignore '}' */
	    break;
	  case 'r': ch = CR_TOK;
	}
	break;
      case 'd': ch = DO_TOK; break;
      case 'f': ch = CL_TOK; break;

      case 'n':
	if (ch2 == 'l')
	  ch = LF_TOK;
	else
	  ch = ND_TOK;
	break;
      case 's':
	if (ch2 == 'e')
	  ch = SE_TOK;
	else
	  ch = SO_TOK;
	break;
      case 't': ch = TA_TOK; break;
      case 'u': ch = UP_TOK; break;
      case 'E':
	{ int c;			/* A log cut short ends here too */
	  while ((c = GETLOGCHAR) != '}' && c != EOF)
	    ;
	}
	ch = ER_TOK;
	break;
    }
  }
  return (ch);
}

/*
 * getoldcommand: retrieve the old command from a logfile we are replaying.
 */

getoldcommand (s)
register char *s;
{ register int charcount = 0;
  char ch = ' ', term = '"', *startpat = "\nC: ";

  while (*startpat && (int) ch != EOF)
  { if ((ch = GETLOGCHAR) != *(startpat++)) startpat = "\nC: "; }

  if ((int) ch != EOF)
  { term = ch = GETLOGCHAR;
    while ((ch = GETLOGCHAR) != term && (int) ch != EOF && charcount++ < 127)
    { *(s++) = ch;
    }
  }

  *s = '\0';
}

/*
 * dosnapshot: add a snapshot to the SHAPSHOT file.
 */

dosnapshot ()
{
  if ((snapshot = wopen (SNAPSHOT, "a")) == NULL)
    saynow ("Cannot write file %s.", SNAPSHOT);
  else
  { printsnap (snapshot);
    fclose (snapshot);
    saynow ("Snapshot added to %s.", SNAPSHOT);
  }
}

/*
 * clearscreen: Done whenever a {ff} is sent by Rogue.  This code is
 * separate so it can be called from replay(), since there is an implicit
 * formfeed not recorded in the log file.   MLM
 */

clearscreen ()
{ register int i, j;

  row = col = 0;
  clear ();
  screen00 = ' ';
  for (i = 0; i < 24; i++)
    for (j = 0; j < 80; j++)
    { screen[i][j] = ' ';
      unsetrc (STUFF, i, j);
    }
  initstufflist ();
  mlistlen = 0;  /* initmonsterlist (); temp hack MLM */
}

/*
 * statusline: Write all about our current status into a string.
 * Returns a pointer to a static area.			MLM
 */

char *
statusline ()
{ static char staticarea[256];
  register char *s=staticarea;

  sprintf (s, "Status: ");

  if (aggravated)		strcat (s, "aggravated, ");
  if (beingheld)		strcat (s, "being held, ");
  if (blinded)			strcat (s, "blind, ");
  if (confused)			strcat (s, "confused, ");
  if (cosmic)			strcat (s, "cosmic, ");
  if (cursedarmor)		strcat (s, "cursed armor, ");
  if (cursedweapon)		strcat (s, "cursed weapon, ");
  if (doublehasted)		strcat (s, "perm hasted, ");
  if (droppedscare)		strcat (s, "dropped scare, ");
  if (floating)			strcat (s, "floating, ");
  if (hasted)			strcat (s, "hasted, ");
  if (protected)		strcat (s, "protected, ");
  if (redhands)			strcat (s, "red hands, ");
  if (Level == didreadmap)	strcat (s, "mapped, ");

  if (*genocided) sprintf (s, "%sgenocided '%s', ", s, genocided);

  sprintf (s, "%s%d food%s, %d missile%s, %d turn%s, (%d,%d %d,%d) bonus",
           s, larder, plural(larder), ammo, plural(ammo), turns, 
           plural(turns), gplushit, gplusdam, wplushit, wplusdam);

  return (s);
}
