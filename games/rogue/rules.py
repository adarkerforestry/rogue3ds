"""Rogue's fixes: copies of vendor/rogue, which is never edited, with the changes below. tools/build.py runs it.

python rules.py OUTPUT_FOLDER     python rules.py --list (a list of the fixes)

Each fix only acts while dc_fixed is set. Without it the code does exactly what the original does.
The one exception is the timers in a save: there the original can only crash.
When a fix changes what a game does, raise .fixes in rogue.c: saves keep the number they were made with.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
VENDOR = ROOT / "vendor" / "rogue"
BUG, COMFORT, WORDS = "bug", "comfort", "words"


def say(old, new):
    """The same message with other words."""
    return '"%s"' % old, '(dc_fixed ? "%s" : "%s")' % (new, old)


# kind, what it does now, what the original does, then (file, old text, new text)...
FIXES = [
    (BUG, "The first thing picked up with an empty pack leaves the floor.",
     "It stays there as well; picking it up again uses memory already given back, and can crash.",
     ("pack.c", "\tpack = obj;\n\tobj->o_packch = pack_char();\n\tinpack++;\n",
      "\tif (dc_fixed)\n\t    pack_room(from_floor, obj);\n\telse\n\t    inpack++;\n"
      "\tpack = obj;\n\tobj->o_packch = pack_char();\n")),
    (BUG, "Monsters hit more easily only while you are asleep, frozen or fainted.",
     "They always get that bonus of 4 in 20 until you've slept or been frozen once and woken up, and hunger "
     "brings it back. This is because a flag is never set at the start.",
     ("fight.c", "    if (!on(*thdef, ISRUN))\n", "    if (dc_fixed && def == &pstats ? no_command != 0 : !on(*thdef, ISRUN))\n")),
    (BUG, "A venus flytrap's grip hurts more with every hit, and resets when you get free.",
     "The increased damage is saved somewhere the flytrap never reads, so its hits stay at 1.",
     ("fight.c", "    if (roll_em(mp, &player, (THING *) NULL, FALSE))\n",
      "    if (dc_fixed && mp->t_type == 'F' && !on(player, ISHELD))\n    {\n\tvf_hit = 0;\n"
      "\tstrcpy(mp->t_stats.s_dmg, \"0x0\");\n    }\n    if (roll_em(mp, &player, (THING *) NULL, FALSE))\n"),
     ("fight.c", "sprintf(monsters['F'-'A'].m_stats.s_dmg,\"%dx1\", ++vf_hit);",
      "sprintf(dc_fixed ? mp->t_stats.s_dmg : monsters['F'-'A'].m_stats.s_dmg,\"%dx1\", ++vf_hit);")),
    (BUG, "A wraith's drain sticks, and you stay at the lower level until you earn the next one.",
     "Your experience is set to what the higher level needs, so the next kill gives the level back, with new "
     "hit points.",
     ("fight.c", "pstats.s_exp = e_levels[pstats.s_lvl-1]+1;",
      "pstats.s_exp = !dc_fixed ? e_levels[pstats.s_lvl-1]+1\n"
      "\t\t\t\t    : pstats.s_lvl > 1 ? e_levels[pstats.s_lvl-2]+1 : 1;")),
    (BUG, "A wand of magic missile works with empty hands.", "Without a weapon in hand it does no damage.",
     ("sticks.c", "\t\tbolt.o_launch = cur_weapon->o_which;\n",
      "\t\tbolt.o_launch = cur_weapon->o_which;\n\t    else if (dc_fixed)\n\t\tbolt.o_launch = -1;\n")),
    (BUG, "Bolts of fire, cold and lightning always do their 6 dice of damage.",
     "Two of the bolt's fields are never set, so it depends on whatever happens to be in memory there.",
     ("sticks.c", "    bolt.o_which = FLAME;\n",
      "    bolt.o_which = FLAME;\n    if (dc_fixed)\n    {\n\tbolt.o_flags = 0;\n\tbolt.o_launch = -1;\n    }\n")),
    (BUG, "Armor and rings of protection help against arrow and dart traps.",
     "Traps check a number that armor never changes.",
     ("move.c", "/*\n * be_trapped:\n",
      "static int\ntrap_arm()\n{\n    int arm = pstats.s_arm;\n\n    if (!dc_fixed)\n\treturn arm;\n"
      "    if (cur_armor != NULL)\n\tarm = cur_armor->o_arm;\n    if (ISRING(LEFT, R_PROTECT))\n\tarm -= cur_ring[LEFT]->o_arm;\n"
      "    if (ISRING(RIGHT, R_PROTECT))\n\tarm -= cur_ring[RIGHT]->o_arm;\n    return arm;\n}\n\n/*\n * be_trapped:\n"),
     ("move.c", "swing(pstats.s_lvl - 1, pstats.s_arm, 1)", "swing(pstats.s_lvl - 1, trap_arm(), 1)"),
     ("move.c", "swing(pstats.s_lvl+1, pstats.s_arm, 1)", "swing(pstats.s_lvl+1, trap_arm(), 1)")),
    (BUG, "A hidden trap doesn't free you from a flytrap.",
     "If you step toward one, the game ignores that you're being held.",
     ("move.c", "    if (!(fl & F_REAL) && ch == FLOOR)\n",
      "    if (!(fl & F_REAL) && ch == FLOOR && !(dc_fixed && on(player, ISHELD)))\n")),
    (BUG, "Monsters that collect things look around again when they enter a room.",
     "The old and new rooms are compared after the old one has been overwritten, so they never differ.",
     ("chase.c", "\tth->t_room = roomin(new_loc);\n", "\toroom = th->t_room;\n\tth->t_room = roomin(new_loc);\n"),
     ("chase.c", "\toroom = th->t_room;\n\tmoat(", "\tif (!dc_fixed)\n\t    oroom = th->t_room;\n\tmoat(")),
    (BUG, "A monster killed by a dragon's fire doesn't get another turn.",
     "If its turn was next, it still takes it.",
     ("chase.c", "\t    if (wastarget && !ce(orig_pos, tp->t_pos))\n",
      "\t    if (dc_fixed && next != NULL)\n\t    {\n\t\tTHING *left;\n\n"
      "\t\tfor (left = mlist; left != NULL && left != next; left = next(left))\n\t\t    continue;\n"
      "\t\tif (left == NULL)\n\t\t    next = next(tp);\n\t    }\n"
      "\t    if (wastarget && !ce(orig_pos, tp->t_pos))\n")),
    (BUG, "A ring of see invisible keeps working when the potion wears off, and the other way around.",
     "The end of one ends both.",
     ("daemons.c", "    register THING *th;\n\n    for (th = mlist;",
      "    register THING *th;\n\n    if (dc_fixed && ISWEARING(R_SEEINVIS))\n\treturn;\n    for (th = mlist;"),
     ("things.c", "\t\tunsee();\n\t\textinguish(unsee);\n",
      "\t\tif (dc_fixed && find_slot(unsee) != NULL)\n\t\t    break;\n\t\tunsee();\n\t\textinguish(unsee);\n")),
    (BUG, "If the Amulet is stolen or thrown away, you no longer have it, and another can be found.",
     "The game still counts you as carrying it, so another one never appears.",
     ("pack.c", "\tdetach(pack, obj);\n    }\n    return nobj;\n",
      "\tdetach(pack, obj);\n\tif (dc_fixed && obj->o_type == AMULET)\n\t    amulet = FALSE;\n    }\n    return nobj;\n")),
    (BUG, "Treasure rooms give each item its own spot.",
     "If a free spot isn't found in time, an item ends up on top of another one or in a wall.",
     ("new_level.c", "\tfind_floor(rp, &mp, 2 * MAXTRIES, FALSE);\n",
      "\tif (!find_floor(rp, &mp, 2 * MAXTRIES, FALSE) && dc_fixed)\n\t    continue;\n")),
    (BUG, "If something you throw is lost, the message uses its correct name.",
     "The name is looked up in the weapon list, even if it wasn't a weapon.",
     ("weapons.c", "\tmsg(\"the %s vanishes as it hits the ground\",\n\t    weap_info[obj->o_which].oi_name);\n",
      "\tif (dc_fixed && obj->o_type != WEAPON)\n\t    msg(\"%s vanishes as it hits the ground\", inv_name(obj, TRUE));\n"
      "\telse\n\tmsg(\"the %s vanishes as it hits the ground\",\n\t    weap_info[obj->o_which].oi_name);\n")),
    (BUG, "With short messages, \"direction:\" is shown.",
     "The game waits for a direction without telling you.",
     ("misc.c", "\t    prompt = \"direction: \";\n",
      "\t{\n\t    prompt = \"direction: \";\n\t    if (dc_fixed)\n\t\tmsg(prompt);\n\t}\n")),
    (BUG, "A potion of magic detection also finds what monsters carry on an otherwise empty level.",
     "If there's nothing on the floor, it doesn't check the monsters.",
     ("potions.c", "\t    if (lvl_obj != NULL)\n\t    {\n\t\twclear(hw);\n",
      "\t    if (lvl_obj != NULL || (dc_fixed && mlist != NULL))\n\t    {\n\t\twclear(hw);\n")),
    (BUG, "Repeat zaps the same wand again, and repeats any other choice.",
     "It only remembers items that were used up from a stack, and says \"you ran out\" for anything else.",
     ("pack.c", "\t    else \n\t\treturn obj;\n",
      "\t    else \n\t    {\n\t\tif (dc_fixed)\n\t\t    last_pick = obj;\n\t\treturn obj;\n\t    }\n")),
    (BUG, "A game saved while you're hallucinating, levitating or sensing monsters goes on after loading.",
     "The timers of these three have no number in the save. After loading, the game runs a function that isn't there"
     " and crashes.",
     ("state.c", "        else if (d_list[i].d_func == NULL)\n            func = 0;",
      "        else if (d_list[i].d_func == visuals)\n            func = 10;\n"
      "        else if (d_list[i].d_func == come_down)\n            func = 11;\n"
      "        else if (d_list[i].d_func == (void (*)()) turn_see)\n            func = 12;\n"
      "        else if (d_list[i].d_func == land)\n            func = 13;\n"
      "        else if (d_list[i].d_func == NULL)\n            func = 0;"),
     ("state.c", "        switch(func)\n        {\n            case 1: d_list[i].d_func = rollwand;",
      """        /* A save from before the fix says -1 for all four: find out which it was. */
        if (func == -1 && d_list[i].d_time < 0)
            func = 10;
        else if (func == -1 && d_list[i].d_arg)
            func = 12;
        else if (func == -1)
            func = on(player, ISHALU) && (!on(player, ISLEVIT) || d_list[i].d_time > 2 * HEALTIME) ? 11 : 13;

        switch(func)
        {
            case 10: d_list[i].d_func = visuals;
                    break;
            case 11: d_list[i].d_func = come_down;
                    break;
            case 12: d_list[i].d_func = (void (*)()) turn_see;
                    break;
            case 13: d_list[i].d_func = land;
                    break;
            case 1: d_list[i].d_func = rollwand;"""),
     # The original does this once, after the loop, to whatever comes behind the table.
     ("state.c", """                    break;
        }
    }

    if (d_list[i].d_func == NULL)
    {
        d_list[i].d_type = 0;
        d_list[i].d_arg = 0;
        d_list[i].d_time = 0;
    }
""", """                    break;
        }

        if (d_list[i].d_func == NULL)
        {
            d_list[i].d_type = 0;
            d_list[i].d_arg = 0;
            d_list[i].d_time = 0;
        }
    }
""")),
    (COMFORT, "Trying something you can't do doesn't cost a turn. This covers a third ring, no ring to take off, nothing"
     " here to pick up, a fight around a corner, something already in use.",
     "All of these give the monsters a turn.",
     ("rings.c", "    if (cur_ring[LEFT] == NULL && cur_ring[RIGHT] == NULL)\n    {\n\tif (terse)\n",
      "    if (cur_ring[LEFT] == NULL && cur_ring[RIGHT] == NULL)\n    {\n\tif (dc_fixed)\n\t    after = FALSE;\n\tif (terse)\n"),
     ("rings.c", "    else\n    {\n\tif (!terse)\n\t    msg(\"you already have a ring on each hand\");\n",
      "    else\n    {\n\tif (dc_fixed)\n\t    after = FALSE;\n\tif (!terse)\n\t    msg(\"you already have a ring on each hand\");\n"),
     ("rings.c", "\tif ((c = readchar()) == ESCAPE)\n\t    return -1;\n",
      "\tif ((c = readchar()) == ESCAPE)\n\t{\n\t    if (dc_fixed)\n\t    {\n\t\tafter = FALSE;\n\t\tmsg(\"\");\n\t    }\n\t    return -1;\n\t}\n"),
     ("misc.c", "\tmsg(\"in use\");\n\treturn TRUE;\n", "\tmsg(\"in use\");\n\tif (dc_fixed)\n\t    after = FALSE;\n\treturn TRUE;\n"),
     ("pack.c", "\t    msg(\"you ran out\");\n",
      "\t{\n\t    if (dc_fixed)\n\t\tafter = FALSE;\n\t    msg(\"you ran out\");\n\t}\n"),
     ("command.c", "\t\t    else {\n\t\t\tif (!terse)\n\t\t\t    addmsg(\"there is \");\n",
      "\t\t    else {\n\t\t\tif (dc_fixed)\n\t\t\t    after = FALSE;\n\t\t\tif (!terse)\n\t\t\t    addmsg(\"there is \");\n"),
     ("command.c", "\t\t\trunch = ch = dir_ch;\n\t\t\tgoto over;\n\t\t    }\n",
      "\t\t\trunch = ch = dir_ch;\n\t\t\tgoto over;\n\t\t    }\n\t\t    else if (dc_fixed)\n\t\t    {\n"
      "\t\t\tafter = FALSE;\n\t\t\tmsg(\"you can't fight around a corner\");\n\t\t    }\n")),
    (COMFORT, "Discoveries are listed by name, with the ones you know first, and looking at the list has no effect on "
     "the game.",
     "The order is rolled with the game's dice each time, so just looking changes what happens next.",
     ("things.c", "    set_order(order, maxnum);\n",
      "    if (!dc_fixed)\n\tset_order(order, maxnum);\n    else\n    {\n\tint j, t;\n"
      "#define LATER(a, b) (info[a].oi_know != info[b].oi_know ? !info[a].oi_know \\\n"
      "\t: strcmp(info[a].oi_know ? info[a].oi_name : info[a].oi_guess ? info[a].oi_guess : \"\", \\\n"
      "\t\t info[b].oi_know ? info[b].oi_name : info[b].oi_guess ? info[b].oi_guess : \"\") > 0)\n"
      "\tfor (i = 0; i < maxnum; i++)\n\t{\n\t    order[i] = t = i;\n"
      "\t    for (j = i; j > 0 && LATER(order[j - 1], t); j--)\n\t\torder[j] = order[j - 1];\n\t    order[j] = t;\n\t}\n    }\n")),
    (COMFORT, "A potion of monster detection that shows you monsters is known from then on.",
     "It asks what you want to call it.",
     ("potions.c", "\t    if (!turn_see(FALSE))\n",
      "\t    if (dc_fixed)\n\t    {\n\t\tif (turn_see(FALSE))\n\t\t    pot_info[P_MFIND].oi_know = TRUE;\n\t\telse\n"
      "\t\t    msg(\"you have a %s feeling for a moment, then it passes\",\n\t\t\tchoose_str(\"normal\", \"strange\"));\n\t    }\n"
      "\t    else if (!turn_see(FALSE))\n")),
    (COMFORT, "Enchanting armor tells you if you aren't wearing any.",
     "There's no message.",
     ("scrolls.c", "\t\tmsg(\"your armor glows %s for a moment\", pick_color(\"silver\"));\n\t    }\n",
      "\t\tmsg(\"your armor glows %s for a moment\", pick_color(\"silver\"));\n\t    }\n"
      "\t    else if (dc_fixed)\n\t\tmsg(\"you feel a strange sense of loss\");\n")),
    (WORDS, "Typos are fixed.",
     "missle, tripy, \"It make you feel\", Onenes, capabilites, \"you pack turns\", \"You have found no trap there\","
     " \"an identify scroll scroll\", \"ring(f)\".",
     ("sticks.c", *say("missle vanishes", "missile vanishes")),
     ("sticks.c", *say("the missle vanishes with a puff of smoke", "the missile vanishes with a puff of smoke")),
     ("potions.c", "    msg(choose_str(pp->pa_high, pp->pa_straight));\n",
      "    msg(choose_str(dc_fixed && type == P_CONFUSE ? \"what a trippy feeling!\" : pp->pa_high, pp->pa_straight));\n"),
     ("potions.c", *say("hey, this tastes great.  It make you feel warm all over",
                        "hey, this tastes great.  It makes you feel warm all over")),
     ("scrolls.c", *say("you feel in touch with the Universal Onenes", "you feel in touch with the Universal Oneness")),
     ("scrolls.c", '"this scroll is an %s scroll"', 'dc_fixed ? "this is a scroll of %s" : "this scroll is an %s scroll"'),
     ("daemons.c", *say("the munchies are interfering with your motor capabilites",
                        "the munchies are interfering with your motor capabilities")),
     ("move.c", *say("you pack turns %s!", "your pack turns %s!")),
     ("rings.c", *say("was wearing %s(%c)", "was wearing %s (%c)")),
     ("command.c", "                        if (!terse)\n                            addmsg(\"You have found \");\n",
      "                        if (!terse && !(dc_fixed && chat(delta.y, delta.x) != TRAP))\n"
      "                            addmsg(\"You have found \");\n"),
     ),
]


# The port uses the same serialization for an in-game save and Rogue's own save command.
PORT_EDITS = [
    ("save.c", """void\nsave_file(FILE *savef)\n{\n    char buf[80];""", """int
rogue_write_save(FILE *savef)
{
    char buf[80] = { 0 };
    encwrite(version, strlen(version)+1, savef);
    sprintf(buf,"%d x %d\\n", LINES, COLS);
    encwrite(buf,80,savef);
    return rs_save_file(savef) || ferror(savef);
}

void
save_file(FILE *savef)
{"""),
    ("save.c", """    encwrite(version, strlen(version)+1, savef);
    sprintf(buf,"%d x %d\\n", LINES, COLS);
    encwrite(buf,80,savef);
    rs_save_file(savef);""", """    rogue_write_save(savef);"""),
    ("state.c", """rs_save_file(FILE *savef)
{
    if (write_error)
        return(WRITESTAT);""", """rs_save_file(FILE *savef)
{
    write_error = FALSE;   /* an I/O error belongs to one attempt */"""),
    # The experience is an int: the original reads past it where long is wider.
    ("io.c", "Exp: %d/%ld", "Exp: %d/%d"),
    # daemon.c's, which rogue.h forgets; a fix needs it
    ("things.c", '#include "rogue.h"', '#include "rogue.h"\nstruct delayed_action *find_slot(void (*func)());'),
    # mvwinch moves the cursor. A failed save must leave the input snapshot intact.
    ("state.c", "rs_write_int(savef, mvwinch(win,row,col))",
     "rs_write_int(savef, win->cell[row][col])"),
    # What the page before the score list says, once more for the page that follows the game.
    ("main.c", """	mvprintw(LINES - 2, 0, "You quit with %d gold pieces", purse);\n""",
     """	mvprintw(LINES - 2, 0, "You quit with %d gold pieces", purse);\n"""
     """	printf("You quit with %d gold pieces.\\n\\n", purse);\n"""),
]


def make(out):
    """Writes every .c file; only touches those that changed, so that nothing is built twice."""
    texts = {p.name: p.read_bytes().decode("latin-1").replace("\r\n", "\n") for p in VENDOR.glob("*.c")}
    for kind, now, before, *edits in FIXES:
        for name, old, new in edits:
            if texts[name].count(old) != 1:
                raise SystemExit("%s: %d places for the fix '%s'\n%s" % (name, texts[name].count(old), now, old))
            texts[name] = texts[name].replace(old, new)
    for name, old, new in PORT_EDITS:
        if texts[name].count(old) != 1:
            raise SystemExit("could not apply the port's save change to " + name)
        texts[name] = texts[name].replace(old, new)
    out.mkdir(parents=True, exist_ok=True)
    for name, text in texts.items():
        data = text.encode("latin-1")
        if not (out / name).is_file() or (out / name).read_bytes() != data:
            (out / name).write_bytes(data)


def fix_list():
    rows = []
    for kind, title in ((BUG, "Bugs"), (COMFORT, "Comfort"), (WORDS, "Words")):
        rows += ["## %s" % title, ""]
        for k, now, before, *edits in FIXES:
            if k == kind:
                rows.append("- %s Before: %s (%s)" % (now, before, ", ".join(sorted({e[0] for e in edits}))))
        rows.append("")
    return "\n".join(rows)


if __name__ == "__main__":
    if "--list" in sys.argv:
        print(fix_list())
    else:
        make(pathlib.Path(sys.argv[1]))
