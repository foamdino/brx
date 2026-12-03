package com.example.shop.service;

import com.example.shop.domain.Order;

public class PriceCalculator {
	public long total(Order o) {
		return o.lines() * 100L;
	}
}
