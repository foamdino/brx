/* brx config: copy this file into your project, fill in what you need, and
 * pass it to the generator:
 *
 *   build/brx <src_dir> architecture.html brx-config.js <report.html>
 *   java src/Brx.java <project_dir> architecture.html brx-config.js <report.html>
 *
 * The generator copies this file into the report as it is. Every key is
 * optional (the values below are the defaults); an unknown key or a value of
 * the wrong type stops the page with a banner saying which. */
const BRX_CONFIG = {
	/* Page title, shown in the tab and the heading. */
	TITLE: "Project",

	/* Areas: the level components are made of. An area is a node id's first
	 * segment, or more for the prefixes listed here (longest matching key
	 * wins), e.g. {app: 2, "app.feature": 3}. A flat project's areas are its
	 * nodes. */
	AREA_DEPTH: {},

	/* Components: {id, title, sub?, rank?, role?, color, members}. members are
	 * area ids. Without rank on any component, rows are computed from the
	 * dependencies between components; with rank on every component, rows
	 * follow rank and edges to a higher rank are flagged. role "band" = bottom
	 * strip, "side" = right-hand column. color = suffix of a --g-<color> token
	 * in the template. RANK_NAMES labels the rank rows, e.g. {1: "domain"}. */
	COMPONENTS: [],
	RANK_NAMES: {},

	/* Checks. Each runs only when the data and config it needs are there; the
	 * page lists the rest under "Not run".
	 * EXPECT_LEAF: ids that should depend on nothing in the project.
	 * EXPECT_ROOTS: ids that nothing uses on purpose (entry points the data
	 *   can't see).
	 * OWN_HEADER_ONLY (C): true if the project's convention is that a .c
	 *   includes only its own .h, and every other include goes in the header.
	 *   Most C projects don't work this way, so it is off; when on, a check
	 *   lists each .c include the header doesn't already pull in.
	 * PRIVATE_INCLUDES (C, with OWN_HEADER_ONLY): {module: [deps its .c
	 *   includes on purpose]}, reported as private by choice.
	 * PURE_COMPONENTS, INFRA_LIBS (Java): component ids that must not import
	 *   any of these library tags.
	 * GENERATIONS: [{title, re}], where each generation of a duplicated flow
	 *   lives; re is matched against ids. */
	EXPECT_LEAF: [],
	EXPECT_ROOTS: [],
	OWN_HEADER_ONLY: false,
	PRIVATE_INCLUDES: {},
	PURE_COMPONENTS: [],
	INFRA_LIBS: [],
	GENERATIONS: [],

	/* Notes: your own analysis, {kind, when?, html}. kind: finding, resolved,
	 * followup (shown before the checks) or caveat (after them). html is a
	 * function given helpers h, so numbers stay current: h.between(x, y,
	 * kind?) leaf edges from under x into y; h.closure(id), h.users(id)
	 * transitive deps and users; h.rank(id) computed layer; h.cycles(level),
	 * h.count(level) for "leaf", "container" or "area"; h.area(id); h.upInto(y)
	 * edges against the intended layering into y; h.ids; h.edgeText(e);
	 * h.code(s).
	 * when: conditions that must hold for the note to stay true; a failing one
	 * is flagged on the page. x and y are id prefixes (whole segments; empty
	 * x = anywhere): "x > y" some edge from under x into y, "x >k y" one of
	 * kind k, "node x" some id is x or under it; "!" negates. Example:
	 *   {kind: "finding", when: ["domain > web"],
	 *    html: h => `domain reaches into web: ${h.between("domain", "web").map(h.edgeText).join("; ")}`} */
	NOTES: [],
};
