# PersistentDataDatabase

A desktop app for managing people, their addresses and their family relations. It is written in C23 with GTK 4 and stores everything in a local SQLite database. The user interface is in German.

## Features

- Person table with a search field that matches names, ID card numbers, social security numbers and addresses.
- Create, edit and delete people. Deleting asks for confirmation.
- Name history: first and last names are stored as periods with from/to dates. Exactly one period of each is current.
- Birth date (entered as `TT-MM-JJJJ`) and gender (männlich, weiblich, divers, inter, offen, keine Angabe).
- Several addresses per person, one of them marked as the main address.
- Mother, father, partnerships with start and end dates, and children shown as cards that open the child's details.
- Family tree window that centers on any person you click.

## Requirements

The project is set up for Windows with [MSYS2](https://www.msys2.org/) (UCRT64 environment). `CMakeLists.txt` points `CMAKE_C_COMPILER` at `C:/msys64/ucrt64/bin/gcc.exe`, so MSYS2 has to be installed in its default location.

Install the toolchain and libraries from an MSYS2 UCRT64 shell:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-gtk4 mingw-w64-ucrt-x86_64-sqlite3
```

You also need CMake 4.4 or newer and Ninja. CLion ships both. Without CLion, install `mingw-w64-ucrt-x86_64-cmake` and `mingw-w64-ucrt-x86_64-ninja` as well.

## Build

In CLion, open the folder and build the `PersistentDataDatabase` target.

From a UCRT64 shell:

```sh
cmake -S . -B build -G Ninja
cmake --build build
```

## Run

Start the program from the project root. It reads its SQL from `src/sql_scripts/` and opens `database.db` relative to the working directory. In CLion, set the run configuration's working directory to `$ProjectFileDir$`.

```sh
./build/PersistentDataDatabase.exe
```

On the first start the app creates `database.db` from `src/sql_scripts/init.sql`. The file is listed in `.gitignore`.

The database schema has a version number (`PRAGMA user_version`, currently 2). The app refuses to open a `database.db` with a different version and prints a warning. There is no automatic migration, so delete an outdated file and let the app create a new one.

## Project layout

| Path | Contents |
| --- | --- |
| `src/main.c` | Opens the database and starts the GTK application |
| `src/database/` | Opening the database, schema check, loading and running SQL scripts |
| `src/services/` | Reading and writing people and addresses (`data.c`), family tree layout (`family_tree.c`) |
| `src/models/` | Data structs and enums, one type per header |
| `src/interface/` | Windows (`entry`, `person`, `tree`), the shared person card, `.ui` templates and `style.css` |
| `src/sql_scripts/` | `init.sql` for the schema and one file per query, grouped by table |

The `.ui` files and `style.css` are compiled into the executable as GResources at build time. The SQL files are read from disk at run time.

## Code style

- `.clang-format` and `.editorconfig` set the formatting.
- `.clang-tidy` enables the readability, performance and const-correctness checks and the naming rules.

Run both before committing. CLion picks up the two files automatically.

## License

MIT, see [LICENSE](LICENSE).
