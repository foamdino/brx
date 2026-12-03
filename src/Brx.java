// SPDX-License-Identifier: 0BSD
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;
import java.util.TreeSet;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.stream.Collectors;
import java.util.stream.Stream;

/**
 * brx for Java: make an architecture report for a Maven/Gradle-layout
 * project. JDK only, no build step (JDK 11+ runs a single source file):
 *
 *   java Brx.java <project_dir> <template.html> <config.js> <report.html>
 *
 * Reads <project_dir>/src/main/java (required), src/test/java, and the XML
 * under src/main/resources and src/main/webapp (all optional). The report is
 * a copy of <template.html> with two regions filled in:
 *
 *   /\* BEGIN GENERATED: brx ... *\/ ... /\* END GENERATED: brx *\/
 *       the data, as a `const BRX = {...}` object (format 1, see DESIGN.md);
 *   /\* BEGIN CONFIG: brx ... *\/ ... /\* END CONFIG: brx *\/
 *       <config.js>, copied as it is.
 *
 * The template is only read. Output is sorted and carries no timestamp or
 * path, so the same project, template and config always produce the same
 * bytes; <report.html> is only rewritten (via a temp file and rename) when
 * those bytes change.
 *
 * An edge A -> B means class A names class B: through an import (single,
 * wildcard or static), a fully-qualified reference, or a same-package simple
 * name. Only classes under src/main/java are nodes; src/test/java is scanned
 * just to count how many test files name each class. Package ids drop the
 * longest package prefix shared by every main class.
 *
 * Exit status: 0 on success (written or unchanged), 1 on error.
 */
public class Brx {
	static final String TOOL = "Brx.java";
	static final String BEGIN = "/* BEGIN GENERATED: brx";
	static final String END = "/* END GENERATED: brx */";
	static final String CFG_BEGIN = "/* BEGIN CONFIG: brx";
	static final String CFG_END = "/* END CONFIG: brx */";

	static final Pattern STRIP = Pattern.compile("//[^\\n]*|/\\*.*?\\*/|\"(?:\\\\.|[^\"\\\\])*\"|'(?:\\\\.|[^'\\\\])*'", Pattern.DOTALL);
	static final Pattern IMPORT = Pattern.compile("^\\s*import\\s+(static\\s+)?([\\w.]+?)(\\.\\*)?\\s*;", Pattern.MULTILINE);
	static final Pattern TYPE_NAME = Pattern.compile("\\b[A-Z]\\w*\\b");
	/* any dotted name; resolve() keeps only those that name a main class */
	static final Pattern FQ_REF = Pattern.compile("\\b[a-z_]\\w*(?:\\.\\w+)+");
	static final Pattern ANNOTATION = Pattern.compile("@(RestController|Controller|ControllerAdvice|Service|Repository|Component|Configuration|Aspect)\\b");

	/* import prefix -> library tag; first match wins, so specific prefixes go first */
	static final String[][] LIBS = {
		{"org.springframework.jdbc", "jdbc"}, {"java.sql", "jdbc"}, {"javax.sql", "jdbc"}, {"com.zaxxer", "jdbc"},
		{"org.springframework.web", "web"}, {"javax.servlet", "web"}, {"javax.ws", "web"},
		{"org.springframework", "spring"},
		{"org.apache.camel", "camel"}, {"javax.jms", "jms"}, {"org.apache.activemq", "jms"},
		{"javax.xml", "xml"}, {"com.fasterxml", "json"}, {"org.quartz", "quartz"},
	};

	static class Cls {
		String fqn, pkg, name, kind = "c", stereo = "";
		int loc, testRefs;
		boolean resourceRef;
		Set<String> libs = new TreeSet<>();
		Set<String> deps = new TreeSet<>();
	}

	static final Map<String, Cls> classes = new TreeMap<>();
	static final Map<String, Set<String>> byPkg = new HashMap<>();
	static String rootPrefix = "";

	public static void main(String[] args) {
		if (args.length != 4) {
			System.err.println("usage: java Brx.java <project_dir> <template.html> <config.js> <report.html>");
			System.exit(1);
		}
		try {
			run(Paths.get(args[0]), Paths.get(args[1]), Paths.get(args[2]), Paths.get(args[3]));
		} catch (IOException | IllegalStateException e) {
			System.err.println("brx-java: " + e.getMessage());
			System.exit(1);
		}
	}

	static void run(Path project, Path template, Path config, Path report) throws IOException {
		for (Path p : List.of(template, config))
			if (Files.exists(report) && Files.isSameFile(report, p))
				throw new IllegalStateException(report + " is the template or the config; the report needs its own file");
		Path main = project.resolve("src/main/java");
		Path test = project.resolve("src/test/java");
		if (!Files.isDirectory(main)) throw new IllegalStateException("no " + main + " directory");

		for (Path p : javaFiles(main)) {
			Cls c = new Cls();
			String rel = main.relativize(p).toString().replace('\\', '/');
			c.fqn = rel.substring(0, rel.length() - 5).replace('/', '.');
			int dot = c.fqn.lastIndexOf('.');
			if (dot < 0) throw new IllegalStateException(p + ": class in the default package");
			c.pkg = c.fqn.substring(0, dot);
			c.name = c.fqn.substring(dot + 1);
			classes.put(c.fqn, c);
			byPkg.computeIfAbsent(c.pkg, k -> new HashSet<>()).add(c.name);
		}
		if (classes.isEmpty()) throw new IllegalStateException("no .java files under " + main);
		rootPrefix = commonPrefix(byPkg.keySet());

		for (Cls c : classes.values()) {
			String src = Files.readString(main.resolve(c.fqn.replace('.', '/') + ".java"), StandardCharsets.UTF_8);
			String code = STRIP.matcher(src).replaceAll(" ");
			c.loc = (int) src.lines().filter(l -> !l.isBlank()).count();
			c.deps.addAll(references(code, c.pkg));
			c.deps.remove(c.fqn);
			Matcher im = IMPORT.matcher(code);
			while (im.find())
				for (String[] lib : LIBS)
					if (im.group(2).startsWith(lib[0])) { c.libs.add(lib[1]); break; }
			Matcher am = ANNOTATION.matcher(code);
			if (am.find()) c.stereo = am.group(1);
			Matcher km = Pattern.compile("\\b(abstract\\s+class|class|interface|enum|record|@interface)\\s+" + Pattern.quote(c.name) + "\\b").matcher(code);
			if (km.find()) {
				String k = km.group(1);
				c.kind = k.startsWith("abstract") ? "a" : k.equals("interface") ? "i" : k.equals("enum") ? "e" : k.equals("@interface") ? "n" : "c";
			}
		}

		/* bean names / FQNs mentioned in XML config (camel.xml, web.xml, ...) */
		StringBuilder res = new StringBuilder();
		for (Path dir : List.of(project.resolve("src/main/resources"), project.resolve("src/main/webapp")))
			if (Files.isDirectory(dir))
				try (Stream<Path> s = Files.walk(dir)) {
					for (Path p : s.filter(Files::isRegularFile).filter(p -> p.toString().endsWith(".xml")).sorted().collect(Collectors.toList()))
						res.append(Files.readString(p, StandardCharsets.UTF_8)).append('\n');
				}
		for (Cls c : classes.values()) {
			String bean = Character.toLowerCase(c.name.charAt(0)) + c.name.substring(1);
			c.resourceRef = res.indexOf(c.fqn) >= 0 || Pattern.compile("[\"':]" + Pattern.quote(bean) + "[\"'?.]").matcher(res).find();
		}

		if (Files.isDirectory(test))
			for (Path p : javaFiles(test)) {
				String code = STRIP.matcher(Files.readString(p, StandardCharsets.UTF_8)).replaceAll(" ");
				String rel = test.relativize(p).toString().replace('\\', '/');
				int slash = rel.lastIndexOf('/');
				String pkg = slash < 0 ? "" : rel.substring(0, slash).replace('/', '.');
				for (String t : references(code, pkg)) classes.get(t).testRefs++;
			}

		write(template, config, report);
	}

	static List<Path> javaFiles(Path root) throws IOException {
		try (Stream<Path> s = Files.walk(root)) {
			return s.filter(p -> p.toString().endsWith(".java")).sorted().collect(Collectors.toList());
		}
	}

	/* longest dotted prefix shared by every package, kept shorter than each
	 * of them so that no package id comes out empty; "" when there is none */
	static String commonPrefix(Set<String> pkgs) {
		List<String> common = null;
		int shortest = Integer.MAX_VALUE;
		for (String p : pkgs) {
			List<String> segs = Arrays.asList(p.split("\\."));
			shortest = Math.min(shortest, segs.size());
			if (common == null) { common = new ArrayList<>(segs); continue; }
			int n = 0;
			while (n < common.size() && n < segs.size() && common.get(n).equals(segs.get(n))) n++;
			common = new ArrayList<>(common.subList(0, n));
		}
		int n = Math.min(common.size(), shortest - 1);
		return n <= 0 ? "" : String.join(".", common.subList(0, n)) + ".";
	}

	/* longest dotted prefix of name that is a known class */
	static String resolve(String name) {
		String n = name;
		while (true) {
			if (classes.containsKey(n)) return n;
			int i = n.lastIndexOf('.');
			if (i < 0) return null;
			n = n.substring(0, i);
		}
	}

	/* every in-repo main class that code (comments and strings stripped) names */
	static Set<String> references(String code, String pkg) {
		Set<String> out = new LinkedHashSet<>();
		List<String> wild = new ArrayList<>();
		Set<String> imported = new HashSet<>();
		Matcher im = IMPORT.matcher(code);
		while (im.find()) {
			String name = im.group(2);
			boolean star = im.group(3) != null;
			if (star && im.group(1) == null && byPkg.containsKey(name)) { wild.add(name); continue; }
			if (!star && im.group(1) == null) imported.add(name.substring(name.lastIndexOf('.') + 1));
			String r = resolve(name);
			if (r != null) out.add(r);
		}
		String body = IMPORT.matcher(code).replaceAll(" ");
		Set<String> names = new HashSet<>();
		Matcher tm = TYPE_NAME.matcher(body);
		while (tm.find()) names.add(tm.group());
		/* a single-type import shadows same-package and wildcard names */
		names.removeAll(imported);
		wild.add(0, pkg);
		for (String w : wild)
			for (String s : byPkg.getOrDefault(w, Set.of()))
				if (names.contains(s)) out.add(w + "." + s);
		Matcher fm = FQ_REF.matcher(body);
		while (fm.find()) {
			String r = resolve(fm.group());
			if (r != null) out.add(r);
		}
		return out;
	}

	static String pkgId(String pkg) {
		return pkg.substring(rootPrefix.length());
	}

	/* node id: package id + "." + class name */
	static String nodeId(Cls c) {
		return pkgId(c.pkg) + "." + c.name;
	}

	/* JS string literal */
	static String q(String s) {
		return "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"") + "\"";
	}

	static String block() {
		StringBuilder b = new StringBuilder();
		b.append(BEGIN).append(" (").append(TOOL).append("). Generated: run brx again rather than editing. */\n");
		b.append("const BRX = {\n");
		b.append("\tformat: 1, tool: ").append(q(TOOL)).append(", lang: \"java\", unit: \"class\", root: ").append(q(rootPrefix)).append(", sep: \".\",\n");
		b.append("\tkinds: {u: \"names the class\"},\n");
		b.append("\tfacts: {\n");
		b.append("\t\tkind:   {default: \"c\", doc: \"kind\", labels: {c: \"class\", a: \"abstract\", i: \"interface\", e: \"enum\", n: \"annotation\"}},\n");
		b.append("\t\tloc:    {default: 0, doc: \"non-blank lines\"},\n");
		b.append("\t\tstereo: {default: \"\", doc: \"Spring stereotype\", root: true},\n");
		b.append("\t\tlibs:   {default: [], doc: \"library tags imported\"},\n");
		b.append("\t\txml:    {default: false, doc: \"named in XML config\", root: true},\n");
		b.append("\t\ttests:  {default: 0, doc: \"test files that name it\"},\n");
		b.append("\t},\n");
		b.append("\tnodes: {\n");
		/* sort by node id, not FQN: the output promises nodes sorted by id */
		List<Cls> sorted = new ArrayList<>(classes.values());
		sorted.sort((x, y) -> nodeId(x).compareTo(nodeId(y)));
		for (Cls c : sorted) {
			List<String> parts = new ArrayList<>();
			if (!c.deps.isEmpty())
				parts.add("e: {u: [" + c.deps.stream().map(d -> q(nodeId(classes.get(d)))).sorted().collect(Collectors.joining(", ")) + "]}");
			List<String> f = new ArrayList<>();
			if (!c.kind.equals("c")) f.add("kind: " + q(c.kind));
			if (c.loc != 0) f.add("loc: " + c.loc);
			if (!c.stereo.isEmpty()) f.add("stereo: " + q(c.stereo));
			if (!c.libs.isEmpty()) f.add("libs: [" + c.libs.stream().map(Brx::q).collect(Collectors.joining(", ")) + "]");
			if (c.resourceRef) f.add("xml: true");
			if (c.testRefs != 0) f.add("tests: " + c.testRefs);
			if (!f.isEmpty()) parts.add("f: {" + String.join(", ", f) + "}");
			b.append("\t\t").append(q(nodeId(c))).append(": {").append(String.join(", ", parts)).append("},\n");
		}
		b.append("\t},\n};\n").append(END);
		return b.toString();
	}

	/* [start, end) of the one region from open to the end of close; refuses unless each marker appears exactly once, in order */
	static int[] region(Path path, String page, String open, String close) {
		int s = page.indexOf(open), e = page.indexOf(close);
		if (s < 0 || e < s || page.indexOf(open, s + 1) >= 0 || page.indexOf(close, e + 1) >= 0)
			throw new IllegalStateException(path + " needs exactly one " + open + " ... " + close + " region");
		return new int[] {s, e + close.length()};
	}

	static void write(Path template, Path config, Path report) throws IOException {
		for (Path p : List.of(template, config))
			if (!Files.isReadable(p)) throw new IllegalStateException("cannot read " + p);
		String page = Files.readString(template, StandardCharsets.UTF_8);
		String cfg = Files.readString(config, StandardCharsets.UTF_8);
		if (cfg.toLowerCase(java.util.Locale.ROOT).contains("</script"))
			throw new IllegalStateException(config + " contains \"</script\", which would end the report's script early");
		int[] d = region(template, page, BEGIN, END), c = region(template, page, CFG_BEGIN, CFG_END);
		if (c[0] < d[1]) throw new IllegalStateException(template + ": the config region must come after the data region");
		String out = page.substring(0, d[0]) + block() + page.substring(d[1], c[0])
			+ CFG_BEGIN + " (" + TOOL + "). Copied from the project's config file. */\n"
			+ cfg + (cfg.endsWith("\n") ? "" : "\n") + CFG_END + page.substring(c[1]);
		if (Files.exists(report) && Files.readString(report, StandardCharsets.UTF_8).equals(out)) {
			System.out.printf("brx-java: %s unchanged%n", report);
			return;
		}
		Path tmp = report.resolveSibling(report.getFileName() + ".tmp");
		Files.writeString(tmp, out, StandardCharsets.UTF_8);
		Files.move(tmp, report, StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
		long edges = classes.values().stream().mapToLong(x -> x.deps.size()).sum();
		System.out.printf("brx-java: wrote %s (%d classes, %d packages, %d edges)%n", report, classes.size(), byPkg.size(), edges);
	}
}
