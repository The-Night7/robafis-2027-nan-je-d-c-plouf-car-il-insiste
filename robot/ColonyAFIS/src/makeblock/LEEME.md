# Librería Makeblock incluida

Copia sin modificar de `src/` de https://github.com/Makeblock-official/Makeblock-Libraries
(versión 3.31.0, commit 21b20bbd), incluida para que el sketch compile en el IDE de
Arduino sin instalar ninguna librería.

Copyright (C) 2012-2016 MakeBlock. Licencia GPL v2 (ver la cabecera de cada fichero).

Única modificación: en `MeConfig.h`, los `#include <utility/...>` se han cambiado a
`#include "utility/..."` para que se encuentren sin instalar la librería.
