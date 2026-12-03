# brx design: one format, one page, any language

Status: implemented (2026-12-03). Language-specific generators each write one
data format; one template draws it; a project's config is its own file. The
README says how to use it; this document says how it is built and why.

## Decisions

| # | Question | Chosen | Rejected | Why |
|---|---|---|---|---|
| 1 | One program for all languages? | A small extractor per language, all writing one format into one page | One tree-sitter program; adapters over jdeps, dependency-cruiser or ripwire; one template per language | Parsing is shared, but resolving a reference to a node is language-specific in every option, so each extractor stays small and native. `ripwire --deps` on `examples/java-shop` resolves no Java import to a file and misses same-package edges. Prior art: compiler front ends feeding one IR (LLVM, GCC); LSIF and SCIP indexers. |
| 2 | Node and edge layout | Map keyed by node id, edges named by id | Indexed rows; separate node and edge lists | Adding a class only touches its own lines, so diffs stay stable; a wrong id is caught by name, while a wrong index silently points at another node. Cost: on a 1,165-class Java project the data grows from 103 KB to 321 KB. |
| 3 | How the page picks views | One renderer driven by a view table of (boxes at level, grouped by, filter) | Views chosen by data depth; a per-language view list | One mechanism, so the languages can't drift. Prior art: Lattix and Structure101 level views; C4 zoom levels; cartographic generalisation. |
| 4 | Component layering | Computed by default; intended once `rank` is set on every component (all-or-nothing) | Intended only; computed only | Start from what the code does; pin intent when known. Mixed ranks are a loader error. Prior art: Lakos levelization (computed); ArchUnit `layeredArchitecture()`, ripwire `--arch` (intended); zoning maps vs land-use surveys. |
| 5 | How checks state what they need | A check table; each row declares `needs`, and the runner gates every row | Each check tests for its own needs; check lists per language | The gate exists once, so a check can't run on default-filled facts by mistake. Prior art: the aviation Minimum Equipment List (14 CFR §91.213). |
| 6 | How is a report made, and where does project config live? | A run reads three inputs (source tree, the template, the project's `brx-config.js`) and writes a new report; the template is never written | Regenerate a copied page in place, with config inside it (the earlier design, with an ownership check on the block); read config out of the previous report | Each input has one owner: the generator makes the data, `architecture.html` holds the engine and layout, the project owns its config. The report is a pure function of the three, so it is deterministic and disposable, nothing hand-written lives in it, and no ownership check is needed. An older report keeps the engine it was made with; the engine depends on the data only through `format`. Prior art: static site generators (Hugo, Jekyll: template + content + config → output). Decided 2026-12-03, replacing "refuse to overwrite another tool's block". |

## 1. Data format

The generator writes the data between these markers (the template holds an
empty block there):

```js
/* BEGIN GENERATED: brx (<tool>). Generated: run brx again rather than editing. */
const BRX = { ... };
/* END GENERATED: brx */
```

| Field | Type | Meaning |
|---|---|---|
| `format` | `1` | Format version. The page refuses a version it doesn't know. |
| `tool` | string | The generator, e.g. `"brx.c"` or `"Brx.java"`. |
| `lang` | string | The source language, e.g. `"c"` or `"java"`. For people reading the data; the page doesn't use it. |
| `unit` | string | Singular noun for a node, e.g. `"module"` or `"class"`. The page uses it in labels and counts. |
| `root` | string | Prefix removed from every id (`""` when there is none). |
| `sep` | one character | Separator between the segments of an id. |
| `kinds` | `{kind: description}` | Edge kinds this generator emits. Must have at least one entry, except in the template's empty block (`tool: ""`, no nodes). |
| `facts` | `{name: {default, doc, root?, labels?}}` | Per-node facts. The type of `default` is the fact's type. `root` marks entry points for "nothing names it": `true` means any non-default value, a list means those values only (brx.c: `hdr` with `root: ["c"]`, since a `.c`-only module is never included). `labels` maps a value to its display text (it may include the default); leaf boxes show the label as a subtitle and are dashed when the value isn't the default. |
| `nodes` | `{id: {e?, f?}}` | One entry per leaf unit. `e` maps each kind to a sorted list of target ids. `f` holds the facts that differ from their defaults. |

Nodes are written one per line, sorted by id, and the block has no timestamp,
so the same source tree always produces the same bytes.

### Java (`examples/java-shop`, complete)

```js
const BRX = {
	format: 1, tool: "Brx.java", lang: "java", unit: "class", root: "com.example.shop.", sep: ".",
	kinds: {u: "names the class"},
	facts: {
		kind:   {default: "c", doc: "kind", labels: {c: "class", a: "abstract", i: "interface", e: "enum", n: "annotation"}},
		loc:    {default: 0, doc: "non-blank lines"},
		stereo: {default: "", doc: "Spring stereotype", root: true},
		libs:   {default: [], doc: "library tags imported"},
		xml:    {default: false, doc: "named in XML config", root: true},
		tests:  {default: 0, doc: "test files that name it"},
	},
	nodes: {
		"domain.Customer": {e: {u: ["util.Strings"]}, f: {loc: 8}},
		"domain.Order": {e: {u: ["domain.Customer", "service.PriceCalculator"]}, f: {loc: 16}},
		"domain.Priced": {f: {kind: "i", loc: 4}},
		"repository.OrderRepository": {e: {u: ["domain.Customer", "domain.Order"]}, f: {loc: 15, stereo: "Repository", libs: ["jdbc", "spring"]}},
		"service.OrderService": {e: {u: ["domain.Order", "repository.OrderRepository", "service.PriceCalculator"]}, f: {loc: 17, stereo: "Service", libs: ["spring"], tests: 1}},
		"service.PriceCalculator": {e: {u: ["domain.Order"]}, f: {loc: 7, xml: true}},
		"util.Slugs": {e: {u: ["util.Strings"]}, f: {loc: 8}},
		"util.Strings": {f: {loc: 7}},
		"web.OrderController": {e: {u: ["domain.Order", "service.OrderService"]}, f: {loc: 16, stereo: "RestController", libs: ["web"]}},
	},
};
```

### C (muze, excerpt)

```js
const BRX = {
	format: 1, tool: "brx.c", lang: "c", unit: "module", root: "", sep: "/",
	kinds: {h: "included by the module's header", c: "included by the module's .c"},
	facts: {
		hdr: {default: "", doc: "files", labels: {"": ".h + .c", h: ".h only", c: ".c only"}, root: ["c"]},
	},
	nodes: {
		"main": {e: {c: ["analysis", "blast", "config", "git", "lang_registry", "log", "repo_scan", "spectre", "state", "ui", "wires"]}, f: {hdr: "c"}},
		"spectre": {e: {h: ["config", "file", "lang_info", "state", "str", "types"], c: ["str"]}},
		"str": {},
		"types": {e: {h: ["str"]}, f: {hdr: "h"}},
	},
};
```

An include in both the header and the `.c` has both kinds (`spectre` → `str`).
C ids are flat because brx.c ignores includes that contain a path. A TS
extractor would use `sep: "/"` with ids like `ui/button`.

## 2. Loader

`load(BRX)` is the only code that reads `BRX`. Every view and check reads the
model it returns instead. On any error it shows a red banner listing the
problems and renders nothing else; config problems are reported on their own,
before the data is checked. Errors are never just `console.warn`ed.

**Rules:**
- `format` is `1`; `sep` is exactly one character.
- No id is empty or has an empty segment.
- No id is a segment-prefix of another id. For example, both `a.B` and
  `a.B.c` can't be nodes, because `a.B` would then be a leaf and a container
  at once.
- A node has only `e` and `f`. Every key in `e` is declared in `kinds`. Every target is an existing id, is
  not the node itself, and appears at most once per kind.
- Every key in `f` is declared in `facts`, and its value has the same type
  as that fact's `default`.
- The config (§6): only known keys, each of its default's type.
- `COMPONENTS`: either every component has a `rank` or none does; ids are
  unique; `role` is absent, `"band"` or `"side"`. A member that isn't an area
  is a check warning, not a loader error, so a first report made with an
  empty config lists what to put in `COMPONENTS`.
- `NOTES`: the rules in §5.

**The model it returns:**
- `node`: one record per id, with `segs`, `f` holding *every* declared fact
  (defaults filled in), `out` (target → set of kinds) and `in` (the
  reverse); `ids`, sorted.
- `depth`: the largest number of segments in any id.
- `LEVEL`, three functions, each mapping a leaf id to the box it belongs to:
  - `leaf(id)`: the id itself.
  - `container(id)`: the id minus its last segment. This level exists only
    when `depth ≥ 2` (Java: package; TS: directory).
  - `area(id)`: the first N segments, where N comes from `AREA_DEPTH` (the
    longest matching prefix key wins, default 1). For a flat C project,
    `area` is `leaf`.
- `mode`: `"computed"` or `"intended"` (decision 4).

From the model, `agg(level)` gives the boxes at a level and every leaf edge
crossing between them: `deps(a)` is `Map(b → [leaf edges])`, and `users(b)`
the reverse. It is computed once per level and cached; box-level counts and
edge samples all come from here.

## 3. View table

One renderer draws every view: boxes at a level, grouped into panels or
bands, optionally filtered to one subtree, with edges from `agg(level)`.

| View | Boxes | Grouped by | Filter | Shown when |
|---|---|---|---|---|
| Components | `area` | component (placement by `mode`) | none | always |
| Layers | `container` if `depth ≥ 2`, else `leaf` | computed layer (longest path over condensed cycles) | none | always |
| Area: *X* | `leaf` | `container` | leaves under area *X*, plus chips for the areas that use it and the areas it uses | `depth ≥ 2` |

So a flat project (C) gets Components and Layers, and a deeper one (Java)
gets Components, Package layers and Area.

**Component placement:**
- **Computed mode:** rows come from component-to-component edges (cycles
  condensed, then longest path). Components in a cycle share a row and get a
  dashed border.
- **Intended mode:** rows come from `rank`, and edges to a higher rank are
  drawn red and counted in a badge.
- **Both modes:** `band` is the bottom strip and `side` the right-hand column.

**Shared behaviour:**
- **Interaction:** hover shows a box's edges, a click pins the selection, and
  a double-click opens the area.
- **Search:** a regex over ids highlights boxes that contain a match.
- **Info bar:** the box's level, component, in and out counts by box, and for
  a leaf every fact that differs from its default, labelled with the fact's
  `doc`.

## 4. Check table

Each row has `{id, title, needs, run}`. `needs` can contain `facts: [...]`,
`kinds: [...]`, `depth: n`, `config: [...]` (config keys that must be
non-empty, or `true` for a boolean key) and `mode: "intended"`. The runner
runs the rows whose needs are met and lists the rest in one line, for
example: "Not run: Largest (needs fact `loc`)".

| Check | Needs |
|---|---|
| Summary | none |
| Component config: unassigned, duplicated or unknown members; band and side components depending upward; components depending on each other (computed mode) | none |
| Expected leaves (an entry that names a missing node is a ✗) | `config: [EXPECT_LEAF]` |
| Cycles at each level (leaf, container, area) | none |
| Pairs that depend on each other (areas) | none |
| Edges against the intended layering, with the packages they land in | `mode: "intended"` |
| Leaves whose users all live in one other area | `depth: 2` |
| Nothing names it: no incoming edge, not an entry point by a `root` fact, not in `EXPECT_ROOTS` | none |
| Most used, most dependencies (fan-in, fan-out) | none |
| Largest | `facts: [loc]` |
| Framework imports in pure components | `facts: [libs]`, `config: [PURE_COMPONENTS, INFRA_LIBS]` |
| Parallel generations | `config: [GENERATIONS]` |
| `.c` includes beyond the module's own header: redundant, private by choice, or hidden | `kinds: [h, c]`, `facts: [hdr]`, `config: [OWN_HEADER_ONLY]` (off by default: most C projects don't follow that convention) |

## 5. Notes

```js
{kind: "finding", when: ["domain > service", "!util > domain"], html: h => `…`}
```

- **`kind`**: one of the four below. Each kind has a section on the page,
  and its own label for a note whose conditions fail.

  | Kind | Label when a condition fails |
  |---|---|
  | `finding` | no longer true |
  | `resolved` | regressed |
  | `followup` | may be done |
  | `caveat` | stale |

  `finding`, `resolved` and `followup` come before the checks; `caveat`
  comes after them, under "How to read this".
- **`html`** is always a function, so computed numbers stay current. `NOTES`
  sits in the config script, which can't see the engine, so the engine passes
  the helpers in as `h` (a frozen object; a note can use only these):
  - `h.between(x, y, kind?)`: leaf edges from under `x` (but not under `y`)
    into `y`, optionally of one kind.
  - `h.closure(id)`, `h.users(id)`: transitive dependencies and users.
  - `h.rank(id)`: the leaf's computed layer.
  - `h.cycles(level)`, `h.count(level)`: cycles (largest first) and box count
    at `"leaf"`, `"container"` or `"area"`; `h.area(id)` for a leaf or
    container.
  - `h.upInto(y)`: edges against the intended layering into `y`.
  - `h.ids`, `h.edgeText(e)`, `h.code(s)`.

  A note whose `html` throws shows as a ✗ line in its section; the rest of
  the page still draws.
- **`when` conditions**, where `x` and `y` are id prefixes (whole
  segments). An empty `x` means "anywhere".

  | Condition | Holds when |
  |---|---|
  | `x > y` | `between(x, y)` is non-empty |
  | `x >k y` | the same, counting only edges that have kind `k` |
  | `node x` | some id equals `x` or starts with `x` + `sep` |
  | `!…` | negates any of the above |

  An edge can have several kinds (a C header included from both the `.h` and
  the `.c` has `h` and `c`), and `>k` holds if any edge has `k`. "Only the
  `.c` includes it" is `"a >c b", "!a >h b"`.

  Loader errors: an entry that isn't an object, an unknown `kind`, `html` not
  a function, `when` not a list, a malformed condition, or a `>k` whose `k`
  isn't in `kinds`.

## 6. Config (the project's `brx-config.js`)

A JS file declaring `const BRX_CONFIG = {...};` (JS, not JSON: notes are
functions and `GENERATIONS` holds regexes). The generator copies it as it is
between `/* BEGIN CONFIG: brx ... */` and `/* END CONFIG: brx */`, after the
data. Every key is optional; the defaults live in one table in the engine
(`CONFIG_DEFAULTS`). The loader stops the page on an unknown key, a value of
the wrong type, or a report with no `BRX_CONFIG` (the template alone uses the
defaults). `brx-config.js` at the repo root is the documented starting point.

| Key | Used by |
|---|---|
| `TITLE` | the tab and the heading |
| `COMPONENTS` | `{id, title, sub?, rank?, role?, color, members}` (members are area ids) |
| `RANK_NAMES` | row labels in intended mode |
| `AREA_DEPTH` | the `area` level: `{prefix: segments}`, longest match wins |
| `EXPECT_LEAF` | expected-leaves check |
| `EXPECT_ROOTS` | ids exempt from "nothing names it" |
| `OWN_HEADER_ONLY` | turns on the `.c` includes check (default `false`) |
| `PRIVATE_INCLUDES` | `.c` includes check |
| `PURE_COMPONENTS`, `INFRA_LIBS` | framework-imports check |
| `GENERATIONS` | parallel-generations check |
| `NOTES` | notes |

## 7. Generators

```sh
build/brx <src_dir> <template.html> <config.js> <report.html>
java src/Brx.java <project_dir> <template.html> <config.js> <report.html>
```

- **brx.c:** `BRX` with `root: ""` and `sep: "/"`; edge kinds `h`/`c`; fact
  `hdr`.
- **Brx.java:** `BRX` with ids `<package id>.<Class>`; the per-class columns
  are facts; `stereo` and `xml` are marked `root`.
- **Both:**
  - Read the template and config; never write either. Refuse when the report
    path is the template or the config.
  - Require each of the four markers exactly once in the template, the config
    region after the data region.
  - Refuse a config containing `</script` (any case), which would end the
    report's script early.
  - Output carries no timestamp or path: same inputs, same bytes (checked:
    relative and absolute invocations give identical files).
  - Write via a temp file and rename; leave the report untouched when its
    bytes are unchanged.
  - Exit 1 on any error.

## Template and examples

`architecture.html` is the template and the one place the engine is edited.
It ships with an empty data block (`tool: ""`, no nodes) and an empty config
region; opened alone, it shows how to make a report from it.

Each example is a directory with its `brx-config.js` and the report made
from it, both committed: `examples/java-shop/` (source included) and
`examples/muze/` (muze's source is not in this repo).

## History

brx began as two programs with two pages: `brx.c` with a C template
(`MODS`), and `Brx.java`, ported from an earlier single-project generator, with a Java
template (`ROOT_PKG`/`PKGS`/`CLASSES`). They were merged in seven steps
(2026-11-30 to 2026-12-03), each checked against the old pages before the
next:

- **Generators** (steps 1–2): the new `BRX` output had no node differences
  from the old output on java-shop, a 1,165-class enterprise Java project
  and muze (46 modules).
- **Loader and views** (3–4): each of seven deliberately broken blocks gave
  its own error. muze's component rows and layer bands, and the large Java project's area,
  package, layer and drill-down counts, matched the old pages.
- **Checks** (5): results matched the old pages on muze and the large Java
  project, except tie order in the fan lists and one check the old Java page
  lacked (a band component depending upward). The C page's link-level `d` edge check
  was dropped: no generator emits `d` edges.
- **Notes** (6): all 30 muze notes and java-shop's 4 came out the same (text,
  computed numbers, state). The old C `a >c b` ("only the .c") became
  `"a >c b", "!a >h b"`.
- **Template, data and config split** (decision 6): reports made from
  template + config matched the in-place pages they replaced; every bad
  input was refused or bannered.
- **Clean up** (7): the Java template removed, the README rewritten.

The first project outside the repo was a 10-module C tool (2026-12-03):
the extracted edges matched its `#include` lines. It
also showed that the `.c` includes check encodes one house style (a `.c`
includes only its own `.h`), so the check became opt-in (`OWN_HEADER_ONLY`).

## Open questions

1. **Moving muze onto brx:** muze keeps its own copy of the old page and
   builds it with its own predecessor generator, `tools/archgen.c`
   (`archgen` markers). Moving it means running brx from muze's build and
   committing `examples/muze/brx-config.js` there as muze's own config.
