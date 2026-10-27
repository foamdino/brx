# brx

brx builds an interactive architecture report for a C project from the
project's `#include "…"` lines. It has two parts:

- **`brx.c`**: a small C tool, built to `build/brx`. It scans a source directory
  and writes the module dependency graph into an HTML page as a JavaScript
  object.
- **`architecture.html`**: a single-file report template, with no external
  dependencies. It reads that object, computes layers, components and checks in
  the browser, and draws two interactive views.

The generated data and your notes about the project live in the same file. brx
rewrites only the generated block, so everything else you write in the page is
left alone.

The `architecture.html` in this repo is a real report for a project called
**muze**. Use it as a worked example. When you adapt it to another project,
replace every muze-specific part (see [Adapting the report to a project](#adapting-the-report-to-a-project)).

---

## Build

Requires a C99 compiler and `curl` (used only by the bootstrap step).

```sh
./bootstrap.sh   # once: fetches vendor/nob.h and builds ./nob
./nob            # builds build/brx (./nob rebuilds itself when nob.c changes)
```

`brx.c` uses only libc and POSIX `<dirent.h>`. You can copy it into another
project and compile it there with `cc -std=c99 -O2 -o brx brx.c`.

## Run

```sh
build/brx <src_dir> <html_file>
```

Example: `build/brx ../myproj/src ../myproj/docs/architecture.html`

| Outcome | stdout / stderr | Exit |
|---|---|---|
| Block rewritten | `brx: updated <file> (N modules)` | 0 |
| Graph unchanged | `brx: <file> unchanged` (file not touched) | 0 |
| Missing markers, unreadable dir/file, limits exceeded | `brx: …` on stderr | 1 |

The output is sorted and has no timestamp, so the same source tree always
produces the same bytes. That makes it safe to run on every build and to commit
the result. brx writes the new page to `<html_file>.tmp` first and then renames
it over the original.

### Hooking it into a project's build

Run brx after each build so the report never goes stale. For a project that
builds with nob:

```c
Nob_Cmd cmd = {0};
nob_cmd_append(&cmd, "build/brx", "src", "docs/architecture.html");
if (!nob_cmd_run(&cmd)) return 1;
```

---

## What brx extracts

**Scope:** only the `.c` and `.h` files directly inside `<src_dir>`. brx does
not recurse into subdirectories.

**Modules:** `name.c` and `name.h` together form one module, `name`. A module
with only one of the two files is still a module, and is marked as
header-only or `.c`-only.

**Edges:** a line counts as an edge when it is `#include "other.h"` (any
spacing around `#` and `include`) and `other` is a module in `<src_dir>`.
These are ignored:

- `#include <…>` (angle-bracket includes)
- includes with a path, like `"sub/x.h"`
- includes of headers that aren't modules (vendored or system headers in quotes)
- a module including its own header

brx does not run the preprocessor. Includes inside `#if 0` or `#ifdef` blocks
still count, and so do includes inside block comments if the line itself starts
with `#`.

**Edge kind:**
- `h`: `name.h` includes `other.h`. This is part of the module's public
  interface.
- `c`: `name.c` includes `other.h` and `name.h` does not.

**Limits** (the `#define BRX_MAX_*` values at the top of `brx.c`): 256
modules, 512 files, 64 includes per file, file names of at most 127
characters, and a generated block of at most 1 MiB. If a project goes over
any of these, brx exits with 1. Raise the limit in `brx.c` and rebuild.

### The generated block

The HTML file must contain exactly this pair of markers, inside a `<script>`
element. brx refuses to run without them:

```js
/* BEGIN GENERATED: brx (brx.c). Do not edit: brx regenerates
 ...
/* END GENERATED: brx */
```

brx replaces everything from the start of the BEGIN marker to the end of the END
marker. The result looks like this:

```js
const MODS = {
	arena:                {hdr: "h"},
	analysis:             {h: ["file", "log"], c: ["blast", "str"]},
	main:                 {hdr: "c", c: ["analysis", "config"]},
	str:                  {},
	"3d_math":            {h: ["str"]},
};
```

- Keys are module names. A key is quoted if it isn't a plain JS identifier.
- `hdr: "h"` means header-only and `hdr: "c"` means `.c`-only. The field is
  absent when the module has both files.
- `h` and `c` are sorted lists of dependency module names. A list is left out
  when it is empty.

**Never hand-edit inside the markers.** brx overwrites that block on every run.
All hand-written configuration goes in the constants that follow the block.

---

## What the report shows

Open the HTML file directly in a browser. It needs no server and no network.

- **Components tab:** modules grouped into the components you define.
  Component rows are computed from component-to-component dependencies, so each
  row depends only on rows below it. A component with `role: "band"` is drawn
  as a full-width strip at the bottom, and one with `role: "side"` as a column
  on the right. Components that depend on each other share a row and get a
  dashed warning border.
- **Layers tab:** each module sits in layer `L(n)`, one above its highest
  dependency, so `L0` holds the true leaves. Modules that are part of an include
  cycle go in a `Cycle` band. Boxes are coloured by component.
- **Interaction:** hover over a module to highlight its dependencies (orange)
  and the modules that depend on it (blue). Click to pin the selection, and
  click again or on the background to unpin. The info bar shows the module's
  layer, its component, and its direct and transitive dependency counts.
- **Checks section**, computed on every page load:
  - Expected leaves (`EXPECT_LEAF`): each one must have zero dependencies.
  - Cycles in the module graph.
  - Component boundaries: modules not in any component, modules in more than one
    component, component members that don't exist, a band or side component
    that depends upward, and components that depend on each other. When there
    are no such problems, it shows the strict bottom-to-top stack of components.
  - `.c` files that include more than their own header, with each extra include
    classified as redundant (already reachable through the header), private by
    choice (`PRIVATE_INCLUDES`), or a hidden dependency.
  - Link-level dependencies (see `d` edges below).
  - Hand-written `NOTES`, each one checked against the live graph.

---

## Adapting the report to a project

Follow these steps in order. Everything you edit is in `architecture.html`, and
all of it is outside the generated block.

### 1. Copy the template and populate `MODS`

```sh
cp architecture.html ../myproj/docs/architecture.html
build/brx ../myproj/src ../myproj/docs/architecture.html
```

The copied file still has muze's `MODS` between the markers. The first brx run
replaces it with your project's modules. Then list your modules from the
generated block. You need the names for the steps below.

### 2. Replace project-specific text

| Where | What to change |
|---|---|
| `<title>` | `muze Architecture` → `<project> Architecture` |
| `<h1>` | `muze — architecture` |
| `#view-components p.sub` | Component names in the prose, such as "Foundation (bottom) and Services (right)". Match your band and side components, or remove the sentence if you have none. |
| `#view-layers p.sub` | Says `src/`, `./nob` and `tools/brx`. Change these to your source dir and to how brx runs in your build (for example `build/brx`). |
| Checks: expected leaves | The string `has no muze deps` in the `/* checks */` script section |
| Checks: link-level dependencies | The fallback `<li>` that mentions `tools/brx` and a dated manual scan. Rewrite it or delete it. |
| `localStorage` key | `"muze-arch-view"` (used twice). Change it to `"<project>-arch-view"` so that reports from different projects don't share the remembered tab. |

### 3. Define `COMPONENTS`

```js
const COMPONENTS = [
	{id: "entry",      title: "Entry point", color: "entry",      members: ["main"]},
	{id: "net",        title: "Networking",  color: "llm",        members: ["http", "socket", "tls"]},
	{id: "services",   title: "Services",    color: "core",       role: "side", members: ["log", "config"]},
	{id: "foundation", title: "Foundation",  color: "foundation", role: "band", members: ["arena", "str"]},
];
```

- `id`: a unique string. `title`: shown in the panel and in the legend.
- `members`: module names exactly as they appear in `MODS`. **Every module must
  be in exactly one component.** Unassigned modules are drawn in an
  "Unassigned" panel and flagged in the checks.
- `role` is optional:
  - `"band"`: the bottom strip. It may depend only on itself. Use it for the
    true foundation, such as allocators, strings and core types.
  - `"side"`: the right-hand column. It may depend only on band components and
    itself. Use it for services that are used from every level, such as
    logging, config and state.
  - No role: the component's row is computed from its dependencies. Array order
    only breaks ties within a row and sets the legend order.
- `color` is the suffix of a CSS token `--g-<color>`. The available tokens are
  `foundation core lang analysis wires ui llm entry algo parse`. The names are
  just labels and can be reused for any purpose. To add a colour, define
  `--g-<name>` in **both** the light `:root` block and the
  `@media (prefers-color-scheme: dark)` block.

To choose good components, group modules by subsystem, usually by shared file
name prefix and by what calls what. Then check the "Component boundaries"
section. A clean result is "components form a strict stack". A "components
depend on each other" warning means either that the grouping is wrong, or that
the project has a real layering problem worth noting.

### 4. Set `EXPECT_LEAF`

```js
const EXPECT_LEAF = ["arena", "str"];
```

List the modules that are meant to be foundational, meaning they have no
dependencies on other modules in the project. The checks section shows ✓ or ✗
for each one, followed by the actual leaves.

### 5. Set `PRIVATE_INCLUDES`

```js
const PRIVATE_INCLUDES = {
	analysis: ["blast", "lang_registry"],
};
```

Use this for includes that a `.c` file makes on purpose, where the module's
header doesn't need them. Listed includes are reported as "private by choice"
instead of as hidden dependencies. Start with `{}` and add an entry only after
you have confirmed that the include really is meant to be private.

### 6. Rewrite `NOTES`

The muze notes in the template are examples only. **Delete all of them** and
write notes for your project, or leave the array empty (`const NOTES = [];`).

```js
{kind: "surprise", when: ["ui > db", "!ui >h db"],
 html: `<code>ui.c</code> reaches into <code>db</code> directly.`},
```

- `kind` decides the section the note appears in: `"surprise"` (layering
  surprises), `"resolved"` (fixed problems) or `"followup"` (open work).
- `html`: the note's text, written as HTML. It is a template literal, so it can
  use computed values such as `${rank.str}` or `${closure("ui", deps).size}`.
- `when` is optional. It is a list of conditions, all of which must hold for
  the note to still be true:

  | Condition | Holds when |
  |---|---|
  | `"a > b"` | `a` depends on `b` (through its header or its `.c`) |
  | `"a >h b"` | `a` depends on `b` through its header |
  | `"a >c b"` | `a` depends on `b` through its `.c` only |
  | `"module x"` | module `x` exists |
  | `"!…"` | negates any of the above |

  If a condition fails, the note is still shown, with a warning: "no longer
  true" (surprise), "regressed" (resolved) or "may be done" (followup). That
  keeps notes from going stale without anyone noticing. Write a `when` for every
  note whose claim can be expressed as a graph fact.

### 7. Link-level (`d`) edges

The page also understands a third edge kind, `d`: a call into another module
through a forward declaration rather than an `#include`. brx cannot detect
these, and anything added to `MODS` by hand is overwritten. Record them in the
"Link-level dependencies" fallback text instead, or extend `brx.c` to emit them.

### 8. Check the result

Open the page and read the checks section. A correctly adapted report has:

- no "not in any component", "in more than one component" or "listed in a
  component but not a module" lines
- no `unknown dep` or `bad note condition` warnings in the browser console
- no muze names left anywhere outside the generated block. For example,
  `rg -n 'muze' docs/architecture.html` should match only real module names in
  your project, if any.

Any remaining ✗ or ⚠ lines are findings about the project itself, such as
cycles, hidden dependencies or upward dependencies. Report them as findings.
Don't change the configuration just to make them go away.

---

## Checklist for an LLM adapting this to a new project

1. Find the project's flat C source dir (the one with the `.c`/`.h` pairs).
2. Build brx (`./bootstrap.sh && ./nob`), copy `architecture.html` into the
   project, and run `build/brx <src> <html>`.
3. Read the generated `MODS` to learn the module names and edges.
4. Replace the project-specific text: title, h1, the two `p.sub` paragraphs, the
   "muze deps" text in the checks, the link-level fallback text, and the
   `localStorage` key.
5. Write `COMPONENTS` so that every module is in exactly one component. Use one
   `band` for the foundation and optionally one `side` for cross-cutting
   services.
6. Set `EXPECT_LEAF`. Set `PRIVATE_INCLUDES = {}` and `NOTES = []`, or write
   new notes with `when` conditions.
7. Re-run brx whenever the includes change, ideally as part of the project's
   build.
8. Open the page. Fix configuration errors in the checks, and report the
   project's architecture findings rather than hiding them.
