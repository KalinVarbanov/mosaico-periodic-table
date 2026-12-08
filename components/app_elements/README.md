# app_elements

Read-only table of the 118 elements (`pt_element(index)`, index = Z - 1).

Every displayed value is a pre-formatted string; `rank[]` holds 0..1000 per
property for the heat-map colour modes (0 = unknown).

`pt_elements_data.c` is generated:

```sh
python tools/gen_elements.py --strict
```

Inputs: `data/pubchem.csv` (PubChem, public domain) and `data/stories.json`
(discoverer, name origin, story text up to 232 characters, three uses, optional
`year` override). `--strict` fails if an element has no story.
