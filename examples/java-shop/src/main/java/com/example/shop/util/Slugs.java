package com.example.shop.util;

/* Named by nothing in main code: shows up under "Classes nothing names". */
public final class Slugs {
	private Slugs() {}

	public static String slug(String s) {
		return Strings.trimmed(s).toLowerCase().replace(' ', '-');
	}
}
