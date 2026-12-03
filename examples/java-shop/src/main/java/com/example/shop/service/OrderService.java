package com.example.shop.service;

import com.example.shop.domain.Order;
import com.example.shop.repository.OrderRepository;
import org.springframework.stereotype.Service;

@Service
public class OrderService {
	private final OrderRepository repository;
	private final PriceCalculator prices = new PriceCalculator();

	public OrderService(OrderRepository repository) {
		this.repository = repository;
	}

	public Order latest() {
		Order o = repository.latest();
		o.setTotal(prices.total(o));
		return o;
	}
}
