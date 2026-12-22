# Investigación del rediseño

Qué se revisó, qué se aprendió y qué decisión salió de ahí. Fecha: 2026-12-22, sobre LightAPO 1.2.26. Lo que no se pudo comprobar está marcado como **sin verificar**.

## Principio

LightAPO es un ecualizador. Debe verse y usarse como un programa de producción musical, sin convertirse en uno: no hay pistas, línea de tiempo ni proyectos. También debe seguir siendo muy rápido y liviano.

## 1. Referencias de interfaz

### Ableton Live

Fuentes: [EQ Eight](https://www.ableton.com/en/manual/live-audio-effect-reference/), [Mixer](https://www.ableton.com/en/manual/mixing/), [novedades de Live 12](https://www.ableton.com/en/release-notes/live-12/).

| Qué hace | Qué se toma |
|---|---|
| EQ Eight tiene hasta ocho filtros que se arrastran: a los lados cambia la frecuencia, arriba y abajo la ganancia | Modo Simple, con 4, 6 u 8 puntos |
| El espectro se dibuja detrás de la curva y se puede apagar | Botón Spectrum en Advanced |
| El medidor muestra pico y RMS a la vez | Medidor Master vertical con los dos valores |
| El mixer se abre y se cierra en la misma ventana, y el control de volumen va a la izquierda del medidor | Panel Mixer plegable, con la misma posición |

### FabFilter Pro-Q 4

Fuentes: [pantalla](https://www.fabfilter.com/help/pro-q/using/eqdisplay), [controles de banda](https://www.fabfilter.com/help/pro-q/using/bandcontrols), [vista general](https://www.fabfilter.com/help/pro-q/using/overview).

| Qué hace | Qué se toma |
|---|---|
| Doble clic agrega una banda y arrastrarla cambia frecuencia y ganancia | Igual en Advanced |
| La rueda del mouse cambia el ancho (Q) | Igual, en Simple y en Advanced |
| Los controles de la banda elegida aparecen abajo: encendido, forma, frecuencia, ganancia, Q, banda anterior o siguiente, borrar | Fila inferior de Advanced, fija en vez de flotante |
| La escala de la curva se puede cambiar | Botón de escala, por ejemplo ±15 dB |

No se toman las bandas dinámicas o espectrales, los modos Mid/Side ni las pendientes variables. Son herramientas de mezcla y alejan a LightAPO de su propósito.

### Logic Pro

Fuentes: [niveles](https://support.apple.com/guide/logicpro/check-levels-lgcp8e96d97b/mac), [analizador del Channel EQ](https://support.apple.com/guide/logicpro/use-the-channel-eq-analyzer-lgcef1edccd9/mac).

- El pico máximo se muestra como número sobre el medidor y se reinicia con un clic. LightAPO mantiene sus números Live y Max con la misma lógica.
- Apple recomienda apagar el analizador cuando no se usa. LightAPO lo calcula solo si se está viendo.

### Temas clásicos

- Winamp: [documentación para crear skins](https://webarchive.library.unt.edu/web/20090111201002/http://dev.winamp.com/wiki/Skin_Developer).
- Windows XP: [estilos visuales de Windows XP](https://en.wikipedia.org/wiki/Windows_XP_visual_styles).

No se encontró una fuente oficial con los colores exactos de esos programas. Por eso Retro 98 y Blue 2001 son paletas propias, **inspiradas** en la época. No usan logos, nombres, imágenes ni recursos originales. Los valores están en [palettes.md](palettes.md).

## 2. Motor de audio y modos del ecualizador

**El motor actual ya puede reproducir Simple y Advanced, sin modificarlo.** La opción `graphic_eq` acepta más de 31 puntos, así que la interfaz puede calcular la curva y entregársela ya resuelta.

Se le pasaron curvas de los modos nuevos y se midió la diferencia entre la curva pedida y la obtenida:

| Curva | Puntos | Error medio | Peor caso |
|---|---|---|---|
| Simple | 256 | 0,01 dB | 0,04 dB |
| Advanced | 256 | 0,05 dB | 0,45 dB |
| Corte muy angosto | 256 | 0,03 dB | 4,55 dB |
| Corte muy angosto | 512 | no registrado | 1,14 dB |

- Reconstruir el filtro toma cerca de 2,4 ms y la latencia es de 127 muestras.
- Los ajustes muy angostos en graves pierden unos 2 dB. Es un límite del motor.
- **Decisión:** usar 512 puntos en Simple y Advanced.

**Compatibilidad:** una versión antigua ignora las opciones que no conoce, así que abre un preset nuevo. Cómo lo *dibuja* está **sin verificar**.

## 3. Medidor y loudness

Fuentes: [EBU R 128](https://en.wikipedia.org/wiki/EBU_R_128), [LUFS](https://en.wikipedia.org/wiki/LUFS), [ITU-R BS.1770-5](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-I!!PDF-E.pdf).

- **Short-term** usa los últimos 3 s; se muestra como "Last 3 s".
- **Integrated** mide desde el último reinicio. Descarta lo que está bajo -70 LUFS y lo que está 10 LU por debajo del promedio.
- Hoy el componente de audio solo publica picos. RMS y LUFS se deben calcular ahí, porque es el único lugar que ve la señal final.
- `meter.bin` es uno solo para todas las salidas. Con dos salidas activas, los valores se mezclarían; hay que separarlos.
- **Sin verificar:** las señales de prueba y la tolerancia que exige [EBU Tech 3341](https://tech.ebu.ch/docs/tech/tech3341.pdf). El documento no se pudo leer; hay que revisarlo antes de escribir esas pruebas.

## 4. Micrófono, conectores y drivers

Fuentes de Microsoft: [KSJACK_DESCRIPTION](https://learn.microsoft.com/en-us/windows/win32/api/devicetopology/ns-devicetopology-ksjack_description), [factor de forma](https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/ne-mmdeviceapi-endpointformfactor), [ganancia automática](https://learn.microsoft.com/en-us/windows/win32/api/devicetopology/nn-devicetopology-iaudioautogaincontrol), [cancelación de eco](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nn-audioclient-iacousticechocancellationcontrol), [efectos de audio](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nn-audioclient-iaudioeffectsmanager).

| Con cualquier driver | Solo si el dispositivo lo ofrece | Solo Realtek |
|---|---|---|
| Volumen, silencio, nivel y formato | Boost y ganancia automática | Cambiar el uso de un conector |
| Ecualizador, mixer, limitador y grabador | Panel, color y estado de cada conector | Aviso al conectar algo en el frente |
| | Reducción de ruido y de eco (Windows 11) | Mostrar cada entrada como un dispositivo |

- **Realtek:** Windows informa si un conector es frontal o trasero y su color. La app hoy muestra todos bajo "Back Panel", y su tarjeta solo tiene espacio para tres filas.
- **USB con el driver de Microsoft:** probado con un Sound Blaster GC7. El ecualizador funciona. Ofrece volumen, silencio y ganancia automática, pero no boost. La página de micrófono actual no lo encuentra, porque solo busca Realtek.
- Si un dispositivo no sabe detectar conexiones, Windows responde siempre "conectado". En ese caso la app no debe mostrar "Plugged in".
- **Sin verificar:** reducción de ruido y de eco en equipos que no son Realtek.

**Decisión:** preguntar a cada dispositivo qué ofrece y mostrar solo eso, en vez de mantener una lista de marcas.

## 5. Error del hover

`setting_row_at` en `src/gui/eq_gui.cpp` contaba los 55 píxeles sobre la lista como si fueran la primera fila. Por eso, al pasar por "Microphone" se iluminaba "Disable front panel popup dialog". Está corregido en la rama local `fix/settings-hover-offset`, separado del rediseño y con una prueba que falla si el error vuelve.

## 6. Peso

| Medición de la 1.2.26 | Valor |
|---|---|
| CPU con la ventana oculta | 0,00 % |
| Memoria privada con la ventana oculta | 6,7 MB |
| Pico de CPU en uso normal | 0,7 % |
| Apps con motor web medidas en el mismo equipo | entre 78 y 710 MB |

**Decisión:** seguir en Win32 y GDI+, sin motor web ni dependencias nuevas.

## 7. Pruebas de interfaz

Fuentes: [Playwright y WebView2](https://playwright.dev/docs/webview2), [FlaUI](https://github.com/FlaUI/FlaUI), [pywinauto](https://pywinauto.readthedocs.io/en/latest/getting_started.html), [WinAppDriver](https://github.com/microsoft/WinAppDriver), [proveedores de UI Automation](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-serversideprovider).

- Playwright solo maneja contenido web. Sirvió para los bocetos, no para la app.
- La app dibuja sus controles a mano, así que eran invisibles para las herramientas de automatización y para los lectores de pantalla.
- La rama local `feat/accessibility` los expone a Windows. Con eso FlaUI ya prueba la app: 35 comprobaciones, 15 repeticiones seguidas sin fallos.

## 8. Diagnóstico

Fuente: [crear issues en GitHub](https://docs.github.com/en/issues/tracking-your-work-with-issues/creating-an-issue).

- GitHub permite abrir un issue ya escrito desde un enlace, pero rechaza los enlaces muy largos y no publica el límite. Copiar el texto evita ese problema.
- Enviar correo desde la app exigiría guardar una clave o mantener un servidor. Abrir el programa de correo del usuario con el borrador no necesita ninguno de los dos.

## 9. Instalación y firma

Fuentes: [reputación de SmartScreen](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation), [opciones de firma](https://learn.microsoft.com/windows/apps/package-and-deploy/code-signing-options), [Smart App Control](https://support.microsoft.com/en-us/windows/security/threat-malware-protection/smart-app-control-frequently-asked-questions), [condiciones de SignPath Foundation](https://signpath.org/terms).

- Firmar ayuda, pero no elimina de inmediato el aviso de SmartScreen: la reputación se gana con descargas.
- La firma de Microsoft para personas solo está disponible en Estados Unidos y Canadá. Por eso se eligió SignPath Foundation, gratuita para código abierto.
- SignPath pide una reputación verificable para programas ejecutables. LightAPO es reciente, así que **podrían rechazar la solicitud**.
