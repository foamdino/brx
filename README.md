# brx

brx draws a project as the **bricks** it is built from: the modules or
classes, what each one depends on, and the layers they fall into. The report
makes it easy to see cycles, units that should be leaves but aren't, and
dependencies that go the wrong way.

A small generator per language reads the source and writes one data format.
One page draws that data for every language: it computes the layers,
components and checks in the browser, with no server and no network. The same
source, template and config always give the same report, byte for byte.

| | C | Java |
|---|---|---|
| Generator | `src/brx.c`, built to `build/brx` | `src/Brx.java`, run with `java src/Brx.java` |
| Unit | module: `name.c` + `name.h` | class, grouped into packages and areas |
| Edges from | `#include "…"` lines | imports, qualified names, same-package names |
| Example | `examples/muze` (a real project) | `examples/java-shop` (source included) |

## Example

muze, a C project of 46 modules. The `analysis` module is pinned: orange
lines go to what it depends on, blue lines come from what uses it, and the
info bar underneath lists both (a superscript `c` marks an include made only
by the `.c` file). Dashed boxes are header-only or `.c`-only modules.

![muze architecture report: component panels with analysis pinned](examples/muze/architecture.png)

The report is [`examples/muze/architecture.html`](examples/muze/architecture.html),
made from [`examples/muze/brx-config.js`](examples/muze/brx-config.js). For a
Java project, see [`examples/java-shop/architecture.html`](examples/java-shop/architecture.html):
nine classes with one deliberate layering problem (`domain.Order` calls
`service.PriceCalculator`, which closes a package cycle).

## Quick start

```sh
./bootstrap.sh && ./nob                     # once: builds build/brx (C only; Java needs no build)
cp brx-config.js ../myproj/brx-config.js    # once: the project's config, edited over time

# C: the directory holding the .c/.h pairs
build/brx ../myproj/src architecture.html ../myproj/brx-config.js ../myproj/docs/architecture.html

# Java: the directory holding src/main/java
java src/Brx.java ../myproj architecture.html ../myproj/brx-config.js ../myproj/docs/architecture.html
```

Open the report in a browser. Before you write any config, its checks list
what is missing: every area that is in no component, the leaves, the cycles.
[Writing the config](#writing-the-config) goes through it step by step.

## How it works

A run reads three inputs and writes a new report. It never writes to any of
the inputs.

| Input | Owner | What it holds |
|---|---|---|
| the source tree | the project | read by the generator to make the data |
| `architecture.html` | brx | the template: the page layout and the engine that draws it |
| `brx-config.js` | the project | components, expected leaves, notes and other settings |

The report is the template with two regions filled in: the data, as a
`const BRX = {...}` object (format 1, described in [DESIGN.md](DESIGN.md)),
and the config file, copied as it is.

- **Deterministic.** Output is sorted and carries no timestamp or path, so it
  is safe to make the report on every build and commit it. The report is only
  rewritten when its bytes change.
- **Disposable.** Nothing hand-written lives in the report, so never edit it:
  change the config and make it again.
- **Self-contained.** One HTML file with no network access; it can be emailed
  or zipped.
- **Old reports stay valid.** A report keeps the engine it was made with. The
  engine depends on the data only through its `format` number, so making a
  report again is what picks up a newer template.

---

## Generators

Both generators exit 0 on success and 1 on any error, and write
`<report>.tmp` first and then rename it into place.

| Outcome | Output | Exit |
|---|---|---|
| Report written | `brx: wrote <report> (N modules)`, `brx-java: wrote <report> (N classes, P packages, E edges)` | 0 |
| Same bytes as the existing report | `… <report> unchanged` (file not touched) | 0 |
| Report path is the template or the config; a template marker missing or repeated; `</script` in the config; an unreadable input; a generator-specific problem (below) | a message on stderr, no report written | 1 |

### C: `brx`

Requires a C99 compiler and `curl` (used only by the bootstrap step).

```sh
./bootstrap.sh   # once: fetches vendor/nob.h and builds ./nob
./nob            # builds build/brx (./nob rebuilds itself when nob.c changes)
build/brx <src_dir> <template.html> <config.js> <report.html>
```

`brx.c` uses only libc and POSIX (`<dirent.h>`, `realpath`). You can copy it
into another project and compile it there with `cc -std=c99 -O2 -o brx brx.c`.
To keep the report current, run it from the project's build. With nob:

```c
Nob_Cmd cmd = {0};
nob_cmd_append(&cmd, "build/brx", "src", "tools/architecture.html", "brx-config.js", "docs/architecture.html");
if (!nob_cmd_run(&cmd)) return 1;
```

What it reads:

- **Scope:** only the `.c` and `.h` files directly inside `<src_dir>`; it
  does not recurse.
- **Modules:** `name.c` and `name.h` together are one module, `name`. A
  module with only one of the two is still a module, marked header-only or
  `.c`-only (the `hdr` fact; a `.c`-only module counts as an entry point).
- **Edges:** a line `#include "other.h"` (any spacing around `#` and
  `include`), where `other` is a module in `<src_dir>`. Angle-bracket
  includes, includes with a path (`"sub/x.h"`), headers that aren't modules,
  and a module's own header are ignored.
- **Edge kinds:** `h` when `name.h` includes it, `c` when `name.c` does. An
  include in both has both kinds.
- **No preprocessor:** includes inside `#if 0` or `#ifdef` still count.
- **Limits** (`BRX_MAX_*` at the top of `src/brx.c`): 256 modules, 512 files, 64
  includes per file, names of at most 127 characters, 1 MiB of data. Going
  over one exits 1; raise it and rebuild.

### Java: `Brx.java`

Requires JDK 11 or later. There is no build step: `java` runs a single source
file directly.

```sh
java src/Brx.java <project_dir> <template.html> <config.js> <report.html>
```

`<project_dir>` is the root of a Maven or Gradle project, the directory that
contains `src/`. It exits 1 when there is no `src/main/java` or a class is in
the default package.

| Read from | Used for |
|---|---|
| `src/main/java/**/*.java` (required) | the classes (nodes) and their dependencies (edges) |
| `src/test/java/**/*.java` | how many test files name each class |
| `src/main/resources/**/*.xml`, `src/main/webapp/**/*.xml` | whether XML config names a class, by fully-qualified name or as a bean name |

- **Nodes:** one per `.java` file under `src/main/java`, named after the
  file; nested classes are not separate nodes. Ids are `package.Class` with
  the longest package prefix shared by every class removed (for example
  `com.example.shop.`), stopping one segment before the shortest package.
- **Edges:** class A depends on class B when A's source, with comments and
  string literals removed, names B through an `import` (single-type, wildcard
  or static), a fully-qualified name, or B's simple name when B is in A's
  package or a wildcard-imported one. A single-type import of a same-named
  class shadows it.
- **Source text only:** a local identifier that shares a same-package class's
  name counts as an edge; wiring done only through Spring by type, XML or
  reflection doesn't.
- **Facts per class:** kind (class, abstract, interface, enum, annotation; a
  record counts as a class), non-blank lines, Spring stereotype (the first of
  `@RestController`, `@Controller`, `@ControllerAdvice`, `@Service`,
  `@Repository`, `@Component`, `@Configuration`, `@Aspect`), library tags (from
  the `LIBS` table in `src/Brx.java`; edit it to recognise other libraries),
  whether XML names it, and how many test files name it. A stereotype or an
  XML mention marks a class as an entry point.

### Another language

Write an extractor that prints the `BRX` format (see [DESIGN.md](DESIGN.md)
§1) and fills the template's two regions the way the two generators do. The
page has no per-language code: it reads the unit noun, the edge kinds and the
facts from the data.

---

## The report

### Views

| View | Shown | What it draws |
|---|---|---|
| Components | always | each area in its component's panel. Panel rows are computed from the dependencies between components, or follow `rank` once every component has one. A `band` component is a strip at the bottom, a `side` one a column on the right. |
| Layers (Package layers) | always | every unit (or package, when ids are at least two levels deep) one layer above the highest one it uses, so L0 uses nothing else. Units in a cycle share a layer and get a dashed border. |
| Area | ids at least two levels deep | one area's packages as panels of classes, with the areas that use it above and the areas it uses below. Open it by double-clicking a box, or with *Open* in the info bar. |

An **area** is an id's first segment, or more for the prefixes in
`AREA_DEPTH`. In a flat project (C), areas are the modules themselves.

Hover a box to show its dependencies (orange) and its users (blue); click to
pin. The info bar lists both, with direct and transitive counts. The search
box takes a regex over ids and highlights the matching boxes. The current view
is in the URL hash, so a link opens the same view.

### Checks

Every check runs on each page load. A check runs only when the data and
config it needs are there; the rest are listed under "Not run", with what each
needs.

| Check | Needs |
|---|---|
| Summary | — |
| Component config: unassigned, duplicated or unknown members; band and side components depending upward; components depending on each other | — |
| Expected leaves | `EXPECT_LEAF` |
| Cycles at each level | — |
| Pairs that depend on each other | — |
| Edges against the intended layering | `rank` on every component |
| Used from one other area only | ids at least two levels deep |
| Nothing names it (no users, not an entry point, not in `EXPECT_ROOTS`) | — |
| Most used, most dependencies | — |
| Largest | a `loc` fact (Java) |
| Framework imports in pure components | a `libs` fact (Java), `PURE_COMPONENTS`, `INFRA_LIBS` |
| Parallel generations | `GENERATIONS` |
| `.c` files including more than their own header: redundant, private by choice, or hidden | `h`/`c` edges and the `hdr` fact (C), `OWN_HEADER_ONLY: true` |

Your notes come before the checks (findings, resolved, open follow-ups) and
after them (caveats, under "How to read this").

A mistake in the data or config (an unknown config key, a value of the wrong
type, a malformed note) stops the page with a banner saying what is wrong.

---

## Writing the config

The config is a JS file declaring `const BRX_CONFIG = {...};`. Every key is
optional; [`brx-config.js`](brx-config.js) lists them all with their defaults
and a comment each. Make the report after each change and read its checks.

1. **Make a first report with the starter config.** The checks then list
   every area under "not in any component", and the leaves and cycles the
   code has.
2. **`TITLE`:** the project name, shown in the tab and the heading.
3. **`AREA_DEPTH`** (Java): if most classes land in one umbrella area, split
   it. Keys are id prefixes and the longest match wins:
   `{app: 2, "app.feature": 3}`.
4. **`COMPONENTS`:** groups of areas, each
   `{id, title, sub?, rank?, role?, color, members}`.
   - `members`: area ids. Every area must be in exactly one component.
   - Without `rank`, rows are computed from the dependencies between
     components: start here, since it shows what the code actually does. Set
     `rank` on every component (all or none) to pin the intended layering;
     edges to a higher rank are then flagged, and `RANK_NAMES` labels the
     rows, e.g. `{1: "domain"}`.
   - `role: "band"`: the bottom strip, which may depend only on band
     components (allocators, strings, core types). `role: "side"`: the right
     column, which may depend only on band and side components (logging,
     config). The check flags either one reaching up.
   - `color`: the suffix of a `--g-<color>` token in the template:
     `algo analysis base core domain entry foundation int lang llm map none
     parse persist platform slice svc switch ui wires`. The names are only
     labels.

   Group by subsystem: shared name prefixes and what calls what. A clean
   result is "components form a strict stack"; "components depend on each
   other" means either the grouping is wrong or the project has a real
   layering problem worth a note.
5. **`EXPECT_LEAF`:** ids meant to depend on nothing in the project. Each
   gets ✓ or ✗.
6. **`EXPECT_ROOTS`:** ids that nothing uses on purpose and that the data
   can't mark as entry points (a class reached only by reflection).
7. **`OWN_HEADER_ONLY`, `PRIVATE_INCLUDES`** (C): set `OWN_HEADER_ONLY: true`
   only if your convention is that a `.c` includes just its own `.h` and every
   other include goes in the header. Most C projects don't work that way, so
   it is off by default. When it is on, a check lists each `.c` include the
   header doesn't already pull in, as a hidden dependency unless
   `PRIVATE_INCLUDES` (`{module: [deps]}`) says it is private on purpose.
8. **`PURE_COMPONENTS`, `INFRA_LIBS`** (Java): component ids whose classes
   must not import any of the listed library tags.
9. **`GENERATIONS`:** flows that exist in more than one version side by
   side, as `{title, re}` with `re` matched against ids.
10. **`NOTES`:** your own analysis, each `{kind, when?, html}`.

    ```js
    {kind: "finding", when: ["domain > web"], html: h =>
    	`domain reaches into web: ${h.between("domain", "web").map(h.edgeText).join("; ")}.`},
    ```

    - `kind`: `finding`, `resolved` or `followup` (before the checks), or
      `caveat` (after them).
    - `html`: a function returning HTML, given helpers `h`, so numbers stay
      current: `h.between(x, y, kind?)`, `h.closure(id)`, `h.users(id)`,
      `h.rank(id)`, `h.cycles(level)`, `h.count(level)`, `h.area(id)`,
      `h.upInto(y)`, `h.ids`, `h.edgeText(e)`, `h.code(s)`.
    - `when`: conditions that must all hold for the note to stay true. `x`
      and `y` are id prefixes (whole segments; an empty `x` means anywhere):

      | Condition | Holds when |
      |---|---|
      | `"x > y"` | some edge goes from under `x` (not under `y`) into `y` |
      | `"x >k y"` | the same, counting only edges of kind `k` (C: `h`, `c`) |
      | `"node x"` | some id is `x` or under it |
      | `"!…"` | negates any of the above |

      A failing condition keeps the note on the page, flagged: "no longer
      true" (finding), "regressed" (resolved), "may be done" (followup) or
      "stale" (caveat). Write a `when` for every note whose claim is a graph
      fact, so it can't go stale unnoticed. In C, "only the `.c` includes
      it" is `"a >c b", "!a >h b"`.

Any ✗ or ⚠ left once the config is right is a finding about the project:
report it rather than changing the config to hide it.

### Checklist for an LLM making a report for a project

1. Find the source: for C, the flat directory with the `.c`/`.h` pairs; for
   Java, the directory containing `src/main/java`.
2. Copy `brx-config.js` into the project and make a first report.
3. Read the report's data block (`const BRX`) for the ids and edges, and its
   checks for the unassigned areas.
4. Write `COMPONENTS` so every area is in exactly one component, without
   `rank` at first. Set `AREA_DEPTH` first if one area holds most of the
   project.
5. Set the other keys that apply, and write notes with `when` conditions for
   what the checks show.
6. Make the report again until the page shows no banner and no config errors
   under "Component config".
7. Hook the generator into the project's build.
8. Report the project's findings; don't tune the config to hide them.

---

## Changing the template

`architecture.html` is the template and the only place the engine is edited.
Its second `<script>` is the engine: the loader (the only reader of `BRX` and
`BRX_CONFIG`), the view table and the check table. To add a colour, define
`--g-<name>` in both the light `:root` block and the dark-mode block. Opened
alone, the template shows how to make a report from it.

After a change, make the examples again and look at them:

```sh
./nob
build/brx <muze>/src architecture.html examples/muze/brx-config.js examples/muze/architecture.html
java src/Brx.java examples/java-shop architecture.html examples/java-shop/brx-config.js examples/java-shop/architecture.html
```

## Repository layout

```
src/brx.c            C generator (libc + POSIX only)
src/Brx.java         Java generator (JDK only, single source file)
architecture.html    the template: page layout and engine, with empty data and config regions
brx-config.js        starter config, every key documented
examples/muze/       muze's config, its report and a screenshot (muze's source is not in this repo)
examples/java-shop/  small Maven-layout Java project, its config and its report
DESIGN.md            the data format, loader, views, checks, notes and the decisions behind them
nob.c, bootstrap.sh  build for the C generator
```

## License

0BSD: use it for anything, no attribution needed. See [LICENSE](LICENSE).
