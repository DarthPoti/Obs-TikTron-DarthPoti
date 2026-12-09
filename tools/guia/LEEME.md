# Imágenes de la guía (by DarthPoti)

Las imágenes de `data/guia/es` y `data/guia/en` (1120×520, se muestran a 560×260) se generan con:

```
python3 gen.py 1.0.0             # crea los .html (es-*, en-*) con la versión de la portada de novedades
node render.js ../../data/guia   # los convierte en PNG con Playwright
```

Después conviene reducirlos a 256 colores para que pesen poco. En cada versión nueva, regenera al menos `novedades.png` (y cambia sus tres líneas en `gen.py`).

El logo, la cabecera de GitHub y las imágenes del instalador son el diseño definitivo de Patricia (TikTron V1.0, propuesta A «Pantalla vertical»): `assets/` e `installer/`. Sus fuentes están en la carpeta de diseño del proyecto.
