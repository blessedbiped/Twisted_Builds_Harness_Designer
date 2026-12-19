# Changelog

## 0.1.2

### At the bench: cut list, colors, text size, a second screen
- **Tick wires off as you cut them.** The BOM *Cut List* opens in cutting order (a `#`
  column) with a **Cut** check box on every row; the summary line counts what is done. Ticks
  are saved with the harness, and a wire whose length changes after it was ticked is
  flagged so it can be cut again. **Clear Cut Marks** starts over.
- **Wire colors in the BOM.** The Wire and Cut List tables show a swatch of each wire's color
  and stripe. *Edit > Preferences > BOM wire colors* can tint whole rows instead (easy to read
  from across the bench) or turn colors off.
- **BOM text size.** A **Text size** drop-down on the BOM tab (8 to 48 pt); Ctrl+wheel over a
  table, Ctrl+= / Ctrl+- and *View > Zoom In / Out* step through it. A BOM in its own window
  has a size of its own, both also set in Preferences.
- **Print the cut list.** *Print...* and *Export PDF...* on the Cut List tab (and in the File
  menu) print just the cut list and cables, with the title block. *File > Print Build
  Package* (**Ctrl+P**) prints the whole package directly to a printer.
- **Pages in their own windows.** *Window > Schematic / Layout / BOM in Its Own Window* moves
  a page into a separate window with the menus (and its toolbar), e.g. the cut list on a TV
  over the bench. *Window > (page) Window* moves it to another screen, full screen (**F11**)
  or back. Windows reopen where you left them while that screen is connected.
- **Arrange table columns.** Drag a column header left or right in any BOM table, the pin
  table or the parts library tables; right-click a header to move, hide or show columns, or
  *Reset Columns*. Each table remembers its layout. The printed cut list follows the Cut List
  tab's columns; CSV export keeps the usual columns. *Edit > Preferences > Remember table
  column widths I drag* keeps widths too (off by default).

### Circuits, splices and sleeving
- **Highlight the whole circuit.** Selecting a wire, pin, splice or connector lights every
  wire of its circuits through the splices, out to the pins, flying leads and eyelets at the
  ends (each eyelet is its own end, ground eyelets included). In a twisted pair the other
  strand is dimmed.
- **Splice positions.** Each splice inside a bundle is labeled with where it goes, e.g.
  *3 inches from J1* (measured from the connector at the end of the bundle), on screen and on
  the printed layout, so staggered splices are easy to place.
- **One sleeve over several segments.** Select the segments of a branch split by splices and
  Properties sets one sleeving on all of them, sized for the largest bundle. Where segments
  with the same sleeving meet at a splice or a bend, the BOM counts one piece.
- **Non-expanding braid.** A sleeving kind *Braided, non-expanding* (fixed-size braid such as
  nylon multifilament) next to *Braided, expanding*, and a seeded *Non-expanding braid* type in
  nominal sizes 1/8 to 1 in. Enter your sleeving's real inside diameter in the parts library.
- **Extra sleeving layers.** A segment's Properties take more sleeving over its own (heat
  shrink over braid, a chafe sleeve at one end), over the whole segment or a length from
  either end, with a fit check and an optional hand-entered cut length. Counted in the BOM.

### Schematic and connectors
- **Large connectors on several sheets** ([#6](https://github.com/twisted-builds-llc/Twisted_Builds_Harness_Designer/issues/6)):
  a connector can show chosen pins on each sheet (right-click > *Schematic Pins*, or "Pins on
  sheet" in its Properties, e.g. `1-25, 61`). Wires are drawn on the sheet where their pin is.
- **Mixed contact sizes** ([#5](https://github.com/twisted-builds-llc/Twisted_Builds_Harness_Designer/issues/5)):
  housings list the contact size of each cavity, and the pin table offers only terminals,
  seals and plugs of that size.
- **Pins on one side** or in reverse order (right-click a connector > *Schematic Pins*).
- **Wires go around connector boxes** in their own lanes; right-click a wire > *Wire Style*
  for rounded square, 45-degree or straight wires.
- **Twisted pairs through splices** (a CAN bus through S1/S2) are drawn as twisted bundles, and
  pairs leaving the same splices are kept apart with their labels staggered.

### Parts library
- **Part fit warnings where you work:** a library terminal or seal that does not suit its wire
  turns its pin table cell red and puts a red ! on the schematic pin. *Edit > Preferences* can
  turn the checks off.
- **Boot library:** straight, angled and breakout heat shrink boots, picked per connector,
  counted in the BOM and checked against the housing and the bundle.
- **More seed parts:** Aptiv Weather Pack, Metri-Pack 150 and 280, TE Superseal 1.5, Molex
  MX150, M22759/16, /18 and /32 wire, Deutsch shrink boot adapter housings and boots. Like all
  seed data these are approximate: check the manufacturer's drawings. Existing libraries get
  new seed entries once; entries you deleted are not added back.

### Everyday editing
- Click empty canvas to deselect everything; right-click empty canvas > *Add Note* there.
- Panels and toolbars open as you left them (Preferences can always show them).
- The Problems panel lists connectors not placed in the layout; a middle double-click fits the
  drawing to the window.

### Compatibility
- Files saved by 0.1.2 use schema 5 and cannot be opened by 0.1.1 or 0.1.0 (they ask you to
  update). Older files open and upgrade automatically.
- Cut marks are stored in the harness file (`progress.json`), column layouts and window places
  in your settings.
