/* brx config for the java-shop example (src/ next to this file). */
const BRX_CONFIG = {
	TITLE: "java-shop",
	COMPONENTS: [
		{id: "entry", title: "Entry points", sub: "REST controllers", rank: 4, color: "entry", members: ["web"]},
		{id: "services", title: "Services", rank: 3, color: "svc", members: ["service"]},
		{id: "persistence", title: "Persistence", sub: "JdbcTemplate SQL", rank: 2, color: "persist", members: ["repository"]},
		{id: "domain", title: "Domain model", rank: 1, color: "domain", members: ["domain"]},
		{id: "base", title: "Base", rank: 0, role: "band", color: "base", members: ["util"]},
	],
	RANK_NAMES: {4: "entry", 3: "application", 2: "adapters", 1: "domain", 0: "base"},
	PURE_COMPONENTS: ["domain", "base"],
	INFRA_LIBS: ["jdbc", "web", "camel", "jms", "spring"],
	NOTES: [
		/* Example notes for the java-shop example: replace them with your own. */
		{kind: "finding", when: ["domain > service"], html: h =>
			`The domain model reaches up into the service layer: ${h.between("domain", "service").map(h.edgeText).join("; ")}. ` +
			`That one edge closes a cycle through service and repository; moving the pricing call into ${h.code("OrderService")} would break it.`},
		{kind: "finding", html: h => {
			const big = h.cycles("container")[0];
			return big ? `The largest package cycle holds ${big.length} of ${h.count("container")} packages (${new Set(big.map(h.area)).size} of ` +
				`${h.count("area")} areas); it is cycle A in Package layers. The mutual-dependency table lists the cheapest pairs to break first: ` +
				`a count of 1–3 on one side is usually a single misplaced class.` : `No package cycles.`;
		}},

		{kind: "caveat", html: h =>
			`Edges come from source text, not compiled bytecode: imports, fully-qualified names, and same-package class names that appear in code ` +
			`(comments and string literals are stripped). A same-package identifier that merely shares a class's name counts as an edge; wiring done ` +
			`only through Spring by type, XML config or reflection doesn't.`},
		{kind: "caveat", html: h =>
			`Components are the <em>intended</em> architecture, written by hand in ${h.code("COMPONENTS")}. If a placement there is wrong, ` +
			`change the config; the violations and badges recompute.`},
	],
};
