SELECT child_id
FROM parent_child
WHERE parent_id = ?1
ORDER BY child_id;
