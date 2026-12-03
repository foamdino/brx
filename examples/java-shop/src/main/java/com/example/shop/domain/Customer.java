package com.example.shop.domain;

import com.example.shop.util.Strings;

public class Customer {
	private final String name;

	public Customer(String name) {
		this.name = Strings.trimmed(name);
	}
}
