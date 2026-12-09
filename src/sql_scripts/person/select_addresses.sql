SELECT a.id, a.street, a.house_number, a.address_supplement, a.postal_code, a.city, a.country_code
FROM person_address pa
         JOIN person p ON p.id = pa.person_id
         JOIN address_overview a ON a.id = pa.address_id
WHERE pa.person_id = ?1
ORDER BY a.id = p.main_address_id DESC, a.id;
