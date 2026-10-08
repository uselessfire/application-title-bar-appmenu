# Vendored libdbusmenuqt

This directory contains a copy of the DBusMenu importer from
[plasma-workspace](https://invent.kde.org/plasma/plasma-workspace/-/tree/v6.7.5/libdbusmenuqt)
v6.7.5, which itself is a Qt 6 port of the import path of Canonical's libdbusmenu-qt.
The code is licensed under `LGPL-2.0-or-later` (see `LICENSES/LGPL-2.0-or-later.txt`);
`com.canonical.dbusmenu.xml` carries no license header and comes from the same project.

Local modifications:

- All types, the importer and the helper functions live in the `AtbDBusMenu`
  namespace. plasmashell may load other plugins that statically link their own copy
  of this library (for example the stock Global Menu applet); the namespace keeps the
  `QMetaType` names of the D-Bus types unique, so the copies cannot interfere.
  The type annotations in `com.canonical.dbusmenu.xml` use the fully qualified names,
  because QtDBus looks some parameter types up by name.
- The logging category is `com.github.uselessfire.applicationtitlebar.appmenu.dbusmenu`.
- A section title (`x-kde-title`) replaces its action without leaking it: the original
  action is deleted, and the title carries the id of the entry. It takes over the text,
  icon, visibility and enabled state of the entry and shows later changes of them. Its
  button stays enabled: libdbusmenu-qt exports titles disabled, which keeps the keyboard
  off them, and a disabled button would look greyed.
- `DBusMenuImporter::menuClosed()` sends the "closed" event for a menu that is shown in
  place of one of the importer's menus.
- A menu refreshed after `AboutToShow` only ignores `LayoutUpdated` until its layout
  arrived. Before, the id stayed marked when no `LayoutUpdated` followed the answer (Qt
  applications announce their changes before they answer), and the next real update,
  e.g. the entries of a menu that was not ready yet, was lost.
- `CMakeLists.txt` was rewritten for this project, the manual test application
  and the outdated `README` were not copied.
