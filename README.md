# Afinador de voces (VST3)

Plugin de afinación de voz con armonizador, hecho con JUCE 8. Se compila solo en GitHub.

## Cómo compilarlo en GitHub (sin instalar nada)
1. Crea un repositorio nuevo en GitHub y sube **todo el contenido de esta carpeta** (incluida la carpeta oculta `.github`).
2. Entra en la pestaña **Actions**. El flujo "Compilar plugin (Windows VST3)" arranca solo con cada subida (también puedes lanzarlo con *Run workflow*).
3. Cuando termine (5–15 min), abre la ejecución y baja el artefacto **Afinador-de-voces-VST3**.
4. Copia la carpeta `Afinador de voces.vst3` a `C:\Program Files\Common Files\VST3` y reescanea plugins en tu DAW.

## Cómo se usa
1. Inserta el plugin en la pista de la voz.
2. Pulsa **Transferir** (Ctrl+T) y dale a reproducir en el DAW: el plugin captura el audio mientras suena.
3. Al parar el DAW (o pulsar Transferir otra vez) analiza la voz y muestra las notas.
4. Edita con las herramientas; al reproducir, el plugin devuelve la voz corregida sincronizada con la línea de tiempo del proyecto.

## Herramientas y atajos
| Tecla | Herramienta | Qué hace |
|---|---|---|
| V | Seleccionar | Selecciona; arrastrar en vertical mueve la nota por semitonos |
| H | Mano | Desplaza la vista |
| P | Lápiz | Pinta la altura destino sobre las notas |
| E | Borrar | Quita todas las ediciones de la nota |
| + / − | Ampliar / Reducir | Zoom con clic (Ctrl+rueda también) |
| C | Cortar | Divide la nota donde haces clic |
| J | Unir | Une la nota con la siguiente |
| T | Tiempo | Arrastrar en horizontal estira la nota |
| M | Desplazamiento | Mueve la nota en el tiempo |
| A | Afinación | Arrastre vertical libre (cents) |
| O / F | Modulación / Fluctuación | Arrastre vertical: cantidad de desviación |
| R | Enderezar | Quita la desviación de la nota |
| S | Suavizar | Arrastre vertical: suaviza la desviación rápida |
| B / N / L / D | Vibrato / Formantes / Amplitud / Fundido | Arrastre vertical sobre la nota |

Doble clic sobre una nota restablece el valor de la herramienta activa. Ctrl+Z deshace, Ctrl+Alt+Z rehace, Ctrl+B alterna A/B.

## Notas importantes
- Procesa la voz en mono (suma de canales). Máximo 6 minutos por transferencia.
- La voz corregida se calcula en segundo plano al editar (puede tardar unos segundos en pistas largas).
- Las ediciones y el audio transferido se guardan dentro del proyecto del DAW.
- Si cambias el nombre del plugin, edita `PRODUCT_NAME` y `PLUGIN_CODE` en `CMakeLists.txt`.
