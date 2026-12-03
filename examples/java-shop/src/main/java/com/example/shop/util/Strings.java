package com.example.shop.util;

public final class Strings {
	private Strings() {}

	public static String trimmed(String s) {
		return s == null ? "" : s.trim();
	}
}
