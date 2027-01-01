## Lit see-through materials (2027-01-01; MkRender 0.60.0)

- glTF materials with alpha mode `BLEND` are see-through and lit, on static models and characters. Before, they were solid on characters and had the glowing magic look on static models.
- Texels with alpha from 0.98 are drawn with the solid meshes; the rest is blended after everything solid, objects far to near. Parts from alpha 0.5 cast shadows.
- **Looks different in existing games**: a static model with `BLEND` keeps the magic look only if its material has an emissive color.
- Checked by MkRender's golden pictures on Linux. **Unchecked in the engine**: DirectX 12, browsers, a real graphics card.
