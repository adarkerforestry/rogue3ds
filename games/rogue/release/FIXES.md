# What is fixed

This is Rogue 5.4.4 with the original's bugs repaired and a few things made more comfortable. Everything that differs is
listed here, with what the original does and the file it's in. Without these changes the port was compared with the
original program over 300 seeds, and every screen was the same.

Rogue's own files are never edited: `games/rogue/rules.py` makes the changes when the game is built, and `python
games/rogue/rules.py --list` prints this list.

## Bugs

- The first thing picked up with an empty pack leaves the floor. Before: It stays there as well; picking it up again uses memory already given back, and can crash. (pack.c)
- Monsters hit more easily only while you are asleep, frozen or fainted. Before: They always get that bonus of 4 in 20 until you've slept or been frozen once and woken up, and hunger brings it back. This is because a flag is never set at the start. (fight.c)
- A venus flytrap's grip hurts more with every hit, and resets when you get free. Before: The increased damage is saved somewhere the flytrap never reads, so its hits stay at 1. (fight.c)
- A wraith's drain sticks, and you stay at the lower level until you earn the next one. Before: Your experience is set to what the higher level needs, so the next kill gives the level back, with new hit points. (fight.c)
- A wand of magic missile works with empty hands. Before: Without a weapon in hand it does no damage. (sticks.c)
- Bolts of fire, cold and lightning always do their 6 dice of damage. Before: Two of the bolt's fields are never set, so it depends on whatever happens to be in memory there. (sticks.c)
- Armor and rings of protection help against arrow and dart traps. Before: Traps check a number that armor never changes. (move.c)
- A hidden trap doesn't free you from a flytrap. Before: If you step toward one, the game ignores that you're being held. (move.c)
- Monsters that collect things look around again when they enter a room. Before: The old and new rooms are compared after the old one has been overwritten, so they never differ. (chase.c)
- A monster killed by a dragon's fire doesn't get another turn. Before: If its turn was next, it still takes it. (chase.c)
- A ring of see invisible keeps working when the potion wears off, and the other way around. Before: The end of one ends both. (daemons.c, things.c)
- If the Amulet is stolen or thrown away, you no longer have it, and another can be found. Before: The game still counts you as carrying it, so another one never appears. (pack.c)
- Treasure rooms give each item its own spot. Before: If a free spot isn't found in time, an item ends up on top of another one or in a wall. (new_level.c)
- If something you throw is lost, the message uses its correct name. Before: The name is looked up in the weapon list, even if it wasn't a weapon. (weapons.c)
- With short messages, "direction:" is shown. Before: The game waits for a direction without telling you. (misc.c)
- A potion of magic detection also finds what monsters carry on an otherwise empty level. Before: If there's nothing on the floor, it doesn't check the monsters. (potions.c)
- Repeat zaps the same wand again, and repeats any other choice. Before: It only remembers items that were used up from a stack, and says "you ran out" for anything else. (pack.c)
- A game saved while you're hallucinating, levitating or sensing monsters goes on after loading. Before: The timers of these three have no number in the save. After loading, the game runs a function that isn't there and crashes. (state.c)

## Comfort

- Trying something you can't do doesn't cost a turn. This covers a third ring, no ring to take off, nothing here to pick up, a fight around a corner, something already in use. Before: All of these give the monsters a turn. (command.c, misc.c, pack.c, rings.c)
- Discoveries are listed by name, with the ones you know first, and looking at the list has no effect on the game. Before: The order is rolled with the game's dice each time, so just looking changes what happens next. (things.c)
- A potion of monster detection that shows you monsters is known from then on. Before: It asks what you want to call it. (potions.c)
- Enchanting armor tells you if you aren't wearing any. Before: There's no message. (scrolls.c)

## Words

- Typos are fixed. Before: missle, tripy, "It make you feel", Onenes, capabilites, "you pack turns", "You have found no trap there", "an identify scroll scroll", "ring(f)". (command.c, daemons.c, move.c, potions.c, rings.c, scrolls.c, sticks.c)
