SELECT a.id, a.street, a.house_number, a.address_supplement, a.postal_code, a.city, a.country_code
FROM address_overview a
WHERE a.id = ?1;
