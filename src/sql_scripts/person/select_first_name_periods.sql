SELECT group_concat(f.name, ' ' ORDER BY n.position), fp.start_date, fp.end_date
FROM first_name_period fp
         JOIN first_name_period_name n ON n.period_id = fp.id
         JOIN first_name f ON f.id = n.first_name_id
WHERE fp.person_id = ?1
GROUP BY fp.id
ORDER BY fp.end_date IS NOT NULL, fp.end_date DESC, fp.id;
