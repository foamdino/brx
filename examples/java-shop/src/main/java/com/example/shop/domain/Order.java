package com.example.shop.domain;

import com.example.shop.service.PriceCalculator;

/* Deliberate layering problem for the example: the domain model reaches up
 * into the service layer, so domain and service form a cycle. */
public class Order {
	private final Customer customer;
	private final int lines;
	private long total;

	public Order(Customer customer, int lines) {
		this.customer = customer;
		this.lines = lines;
	}

	public int lines() { return lines; }
	public void setTotal(long total) { this.total = total; }
	public long recomputedTotal() { return new PriceCalculator().total(this); }
}
