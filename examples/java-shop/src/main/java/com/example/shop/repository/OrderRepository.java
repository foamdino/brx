package com.example.shop.repository;

import com.example.shop.domain.Customer;
import com.example.shop.domain.Order;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.stereotype.Repository;

@Repository
public class OrderRepository {
	private final JdbcTemplate jdbc;

	public OrderRepository(JdbcTemplate jdbc) {
		this.jdbc = jdbc;
	}

	public Order latest() {
		return new Order(new Customer("example"), 1);
	}
}
