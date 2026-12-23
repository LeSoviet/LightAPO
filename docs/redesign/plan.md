# Plan final del rediseño

Fecha: 2026-12-22. Los bocetos están aprobados ([sketches](sketches/)) y las 14 etapas están programadas. Falta que Daniel las revise y probar la app instalada.

La investigación que respalda cada decisión está en [research.md](research.md) y los colores en [palettes.md](palettes.md).

## Objetivo

Que LightAPO se vea y se use como un programa de producción musical, sin dejar de ser un ecualizador rápido y liviano. Todo queda en una ventana, ordenado y entendible sin explicación.

## Decisiones y motivos

| Tema | Decisión | Por qué | Alternativa descartada |
|---|---|---|---|
| Tecnología | Seguir en Win32 y GDI+ | La app usa 6,7 MB. Las apps con motor web medidas usan entre 78 y 710 MB | Interfaz web o una biblioteca nueva |
| Distribución | Ecualizador al centro, Master a la derecha, grabador y mixer abajo | Es el orden de los programas de música y deja el ecualizador como protagonista | Pestañas, que esconden el medidor y el grabador |
| Mixer | Panel plegable, cerrado al inicio. Al abrirlo se achica la curva | Todo queda en una ventana de tamaño fijo, como en el boceto | Ventana aparte, como hoy |
| Modos | La interfaz calcula la curva y entrega 512 puntos al motor actual | No toca el componente que corre dentro del audio de Windows | Agregar filtros nuevos al motor: más riesgo sin mejora audible en la mayoría de los casos |
| Cantidad de bandas | Se elige solo para Simple: 4, 6 u 8. Advanced llega a 24 y Original queda en 31 | Cada modo tiene una regla fácil de recordar | Una sola cantidad para todos los modos |
| Cambio de modo | Cada modo guarda sus bandas. Solo el punto Bass es común | Cambiar de modo nunca borra trabajo | Compartir bandas y avisar antes de reducirlas, como decía el entregable 1 |
| Presets actuales | Se abren en Original, sin cambios | Nadie pierde ni oye distinto lo que ya tenía | Convertirlos a los modos nuevos |
| Bass freq | Un punto que se arrastra en la curva. En Original, dos perillas y cuatro atajos | Se ve y se oye lo que se está moviendo | El control actual |
| Preamp | Perilla en la columna Master, junto a Auto clip | Es la ubicación del boceto aprobado | Barra superior |
| Auto clip | Atenuado si el limitador está encendido | En ese caso la app ya lo ignora, pero no lo dice | Dejarlo activo sin efecto |
| Medidor | Vertical, con pico, RMS, números y LUFS, calculado en el componente de audio | Es el único lugar que ve la señal final | Calcularlo en la interfaz desde la copia del grabador, que es anterior al ecualizador |
| Source | Pasa a Settings, Recording: PC audio, Microphone o Both | Se cambia pocas veces y necesita una explicación corta | Dejarlo en la ventana principal |
| Drivers | Preguntar a cada dispositivo qué ofrece | Sirve para cualquier marca, incluso futuras | Una lista de marcas |
| Send report | Muestra el texto y abre un borrador en el correo del usuario | La app no guarda claves ni necesita servidor | Enviarlo desde la app |
| Temas | Seis tablas de colores, sin imágenes | No agregan peso y son fáciles de revisar | Skins con imágenes |
| Violeta | Fijo por defecto, con opción de usar el color de Windows | Hoy depende de Windows, así que cada persona ve uno distinto | Tomarlo siempre de Windows |
| Pruebas | FlaUI en un escritorio invisible | Prueba la app real y no interrumpe a quien usa el PC | Playwright, que no maneja apps nativas |

## Qué cambia y dónde

| Requisito | Archivos principales |
|---|---|
| Ventana, Settings, tooltips, grabador | `src/gui/eq_gui.cpp`, `src/gui/tray.cpp` |
| Modos del ecualizador | `src/common/config_format.*`, más archivos nuevos para el cálculo y la vista |
| Medidor y LUFS | `src/apo/LightAPO.cpp`, `src/common/meter_shared.h` |
| Mixer y limitador | `src/gui/mixer_window.*` se reemplaza; se reutilizan `mixer_sessions.*` y `mixer_logic.h` |
| Micrófono y conectores | `src/gui/rtk_audio.*`, más un módulo genérico nuevo |
| Diagnóstico | `src/gui/diagnostics*.cpp` |
| Temas | `src/gui/ui_theme.h` y todas las ventanas |

## Antes del rediseño

Estos arreglos ya están programados y probados en ramas locales, sin subir. El rediseño parte sobre ellos:

1. `fix/installer-hardening`
2. `fix/clean-uninstall`
3. `fix/settings-hover-offset`
4. `fix/minimize-to-taskbar`
5. `fix/recording-on-shutdown`
6. `feat/accessibility`, que va encima de los cinco anteriores

La preparación para la firma está en otra rama local y no bloquea el rediseño.

## Etapas

Cada etapa es un PR pequeño que deja la app funcionando. Van una después de otra, porque casi todas tocan `eq_gui.cpp`.

| # | Etapa | Qué entrega | Cómo se verifica |
|---|---|---|---|
| 1 | Base de temas | Dark con sus fondos y acentos, Light, y la página Appearance | Capturas en cada combinación; ningún color escrito en el código de dibujo |
| 2 | Settings | "More" pasa a Settings, con siete secciones y tooltips | Clic, hover y teclado en cada opción; el error del hover no vuelve |
| 3 | Ventana principal | Nueva distribución con los controles actuales y la columna Master | Capturas a 100, 125, 150 y 200 %; todo lo que hoy se puede hacer sigue disponible |
| 4 | Medidor | Pico, RMS y LUFS, separados por salida | Señales de prueba con valor conocido en `test_com`; mezcla de DLL e interfaz de versiones distintas |
| 5 | Mixer integrado | Panel plegable con el limitador; se elimina la ventana aparte | Volumen, paneo, silencio y solo; restaurar tras un cierre inesperado |
| 6 | Cálculo de los modos | Bandas, curva y formato de presets, sin interfaz | Comparar la curva pedida con la obtenida; abrir los presets actuales y dañados |
| 7 | Simple y Bass | Puntos que se arrastran y las perillas de Original | Arrastre, rueda y teclado; Original suena igual que antes |
| 8 | Advanced | Hasta 24 bandas y seis formas | Agregar, borrar, apagar y mover; guardar y volver a abrir |
| 9 | Spectrum | Sonido detrás de la curva | CPU con la ventana visible y oculta; se detiene al ocultarla |
| 10 | Grabador | Botones nuevos, perilla y barra de micrófono | Grabar, pausar, seguir y detener; el archivo se reproduce y el audio del PC sigue sin ecualizar |
| 11 | Micrófono y conectores | Página genérica y distribución correcta de conectores | Un equipo Realtek y uno USB; datos simulados para otros |
| 12 | Diagnóstico | Copy como issue y Send report | El texto mostrado es igual al copiado y al enviado, sin rutas personales |
| 13 | Temas restantes | Retro 98, Blue 2001, Studio y Paper | Capturas de cada pantalla en cada tema y comprobación de contraste |
| 14 | Presets y Recordings | Las dos ventanas restantes con los temas y accesibles | Pruebas de teclado y lector de pantalla |

En todas se corre además la lista de comprobación de la skill `lightapo-redesign`: compilación, pruebas del motor, pruebas de interfaz, capturas y peso.

### Dónde quedó cada etapa

Algunas etapas se juntaron porque tocaban lo mismo. Cada rama va sobre la anterior.

| Rama | Etapas |
|---|---|
| `redesign/01-themes` | 1 y 13 |
| `redesign/02-eq-modes` | 6 |
| `redesign/03-meter` | 4 |
| `redesign/04-window` | 2, 3 y 10 |
| `redesign/05-mixer` | 5 |
| `redesign/06-simple-advanced` | 7 y 8 |
| `redesign/07-spectrum` | 9 |
| `redesign/08-devices` | 11 |
| `redesign/09-diagnostics` | 12 |
| `redesign/10-windows` | 14. Presets y Recordings quedaron como páginas de la ventana, no como ventanas aparte |
| `redesign/11-docs` | README, imágenes y documentos |
| `redesign/12-settings` | Orden de Settings y página Appearance, tras la primera prueba |
| `redesign/13-remember` | La app se abre con lo último usado, guardado o no |
| `redesign/14-fixes` | Sin chasquidos al pasar del máximo (`fix/audio-crackle`) y el rango de Advanced se recuerda |
| `redesign/15-resize` | La ventana cambia de tamaño, se maximiza y recuerda cómo quedó |

## Estimación

Es el **tiempo de trabajo de Claude**, con compilación y pruebas locales. No incluye tu revisión ni la de Daniel, las esperas de GitHub, la instalación ni las pruebas en equipos de otras personas.

Se basa en lo que tomaron los PR 1 a 6: unas 1.900 líneas nuevas en cerca de 40 minutos, con sus pruebas. Las etapas del rediseño se calcularon más lentas, porque requieren revisar capturas.

| # | Etapa | Mejor | Realista | Peor |
|---|---|---|---|---|
| 1 | Base de temas | 6 min | 12 min | 30 min |
| 2 | Settings | 10 min | 18 min | 45 min |
| 3 | Ventana principal | 10 min | 20 min | 50 min |
| 4 | Medidor | 8 min | 15 min | 40 min |
| 5 | Mixer integrado | 12 min | 22 min | 55 min |
| 6 | Cálculo de los modos | 8 min | 15 min | 40 min |
| 7 | Simple y Bass | 10 min | 18 min | 45 min |
| 8 | Advanced | 10 min | 18 min | 45 min |
| 9 | Spectrum | 6 min | 12 min | 35 min |
| 10 | Grabador | 6 min | 12 min | 30 min |
| 11 | Micrófono y conectores | 12 min | 25 min | 70 min |
| 12 | Diagnóstico | 5 min | 8 min | 20 min |
| 13 | Temas restantes | 6 min | 12 min | 30 min |
| 14 | Presets y Recordings | 8 min | 15 min | 40 min |
| | **Total** | **cerca de 2 h** | **cerca de 3 h 45 min** | **cerca de 9 h 30 min** |

El peor caso supone rehacer partes tras probarlas: sobre todo las etapas 4, 5 y 11, que dependen del equipo y de Windows.

## Riesgos

| Riesgo | Qué se hace |
|---|---|
| Daniel prefiere otra dirección | Se conversa antes de programar. Las etapas 1, 2, 4, 11 y 12 sirven aunque cambie el resto |
| La app se vuelve más pesada | Se mide en cada etapa contra los límites de la skill; si los pasa, no se une |
| Un preset nuevo se ve mal en una versión antigua | El sonido se conserva porque los puntos ya van calculados. El dibujo está **sin verificar** y se prueba en la etapa 6 |
| Cortes muy angostos poco precisos | Con 512 puntos el peor caso medido es 1,14 dB. Se limita el ancho mínimo si hace falta |
| El medidor falla al mezclar versiones | La estructura compartida cambia de identificador; si no coincide, el medidor queda vacío |
| Spectrum usa una copia temporal del audio | Se borra al detenerlo, igual que hace hoy el grabador, y solo funciona con Advanced visible |
| Curva pequeña con el mixer abierto | Se acepta como en el boceto. Si molesta en Advanced, la ventana puede crecer hacia abajo |
| Personas acostumbradas al modo claro de Windows | Dark es el valor por defecto; Light queda a un clic en Appearance |
| Un arreglo rompe otro | PR pequeños, en orden, con las pruebas de interfaz desde la etapa 1 |

## Sin verificar

- Instalación y desinstalación reales con los arreglos 1 a 6, y sus pruebas automáticas en GitHub.
- Una grabación real durante el apagado de Windows, y el uso con el Narrador.
- El medidor, LUFS y Spectrum con sonido real en la app instalada. Con sonido de prueba, la ventana usa 0,19 % de CPU y 0,46 % con Spectrum.
- Señales y tolerancias de EBU Tech 3341.
- Reducción de ruido y de eco en equipos que no son Realtek.
- El borrador de correo con textos largos: algunos programas podrían cortarlo. Si ocurre, se copia el texto y se abre un borrador vacío.
- Los conectores y valores de los bocetos son ejemplos, no lecturas de un equipo.

## Qué falta decidir

- La opinión de Daniel sobre el diseño, el orden y los nombres de los temas: Studio Gray, Studio Black, Retro 98, Blue 2001 y Paper.
- El correo que recibirá los reportes. Hasta entonces, Send report no aparece.
