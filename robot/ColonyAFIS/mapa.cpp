#include "mapa.h"
#include "config.h"

const char* nombreRecurso(uint8_t r) {
  switch (r) {
    case R_AGUA: return "AGUA";
    case R_ENERGIA: return "ENERGIA";
    case R_MATERIAL: return "MATERIAL";
    case R_NINGUNO: return "NINGUNO";
    default: return "DESCONOCIDO";
  }
}
const char* nombreZona(uint8_t z) {
  static const char* const n[] = {"OBSERVACION", "HABITAT", "GRANJA", "INDUSTRIA", "RECICLAJE"};
  return z < N_ZONAS ? n[z] : "NINGUNA";
}
const char* nombreInfra(uint8_t i) { return i < N_INFRAS ? nombreZona(zonaDeInfra(i)) : "NINGUNA"; }
const char* nombreEstado(uint8_t e) {
  static const char* const n[] = {"ESTABLE", "ALERTA", "CRISIS", "CRITICO", "COLAPSO", "DESCONOCIDO"};
  return e <= T_DESCONOCIDO ? n[e] : "DESCONOCIDO";
}
uint8_t recursoDeLetra(char c) {
  switch (c) {
    case 'A': case 'a': return R_AGUA;
    case 'E': case 'e': return R_ENERGIA;
    case 'M': case 'm': return R_MATERIAL;
    default: return R_DESCONOCIDO;
  }
}

void huellaRobot(const Pose& p, float e[4][2]) {
  const float r = p.h * DEG_TO_RAD;
  const float c = cos(r), s = sin(r);
  const float adel[4] = {FRENTE_SUELO_CM, FRENTE_SUELO_CM, -DIST_TRASERA_CM, -DIST_TRASERA_CM};
  const float lat[4] = {MEDIO_ANCHO_CM, -MEDIO_ANCHO_CM, -MEDIO_ANCHO_CM, MEDIO_ANCHO_CM};
  for (uint8_t i = 0; i < 4; i++) {
    e[i][0] = p.x + adel[i] * c - lat[i] * s;
    e[i][1] = p.y + adel[i] * s + lat[i] * c;
  }
}

// Teorema del eje separador entre la huella (rectángulo orientado) y un rectángulo alineado
bool huellaTocaRect(const Pose& p, float x0, float y0, float x1, float y1) {
  float e[4][2];
  huellaRobot(p, e);
  float mnx = e[0][0], mxx = e[0][0], mny = e[0][1], mxy = e[0][1];
  for (uint8_t i = 1; i < 4; i++) {
    mnx = min(mnx, e[i][0]); mxx = max(mxx, e[i][0]);
    mny = min(mny, e[i][1]); mxy = max(mxy, e[i][1]);
  }
  if (mxx < x0 || mnx > x1 || mxy < y0 || mny > y1) return false;
  // Ejes del robot
  const float r = p.h * DEG_TO_RAD;
  const float ejes[2][2] = {{cos(r), sin(r)}, {-sin(r), cos(r)}};
  const float rx[4] = {x0, x1, x1, x0}, ry[4] = {y0, y0, y1, y1};
  for (uint8_t k = 0; k < 2; k++) {
    float a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9;
    for (uint8_t i = 0; i < 4; i++) {
      float pa = e[i][0] * ejes[k][0] + e[i][1] * ejes[k][1];
      float pb = rx[i] * ejes[k][0] + ry[i] * ejes[k][1];
      a0 = min(a0, pa); a1 = max(a1, pa); b0 = min(b0, pb); b1 = max(b1, pb);
    }
    if (a1 < b0 || b1 < a0) return false;
  }
  return true;
}

int8_t yacimientoTocado(const Pose& p) {
  int8_t res = -1;
  for (uint8_t i = 0; i < N_YAC; i++) {
    if (huellaTocaRect(p, YAC_CX[i] - YAC_LADO / 2 - ANCHO_LINEA, YAC_Y0 - ANCHO_LINEA,
                       YAC_CX[i] + YAC_LADO / 2 + ANCHO_LINEA, YAC_Y1 + ANCHO_LINEA)) {
      if (res != -1) return -2;
      res = i;
    }
  }
  return res;
}

bool huellaFueraDeLimites(const Pose& p, float margen) {
  float e[4][2];
  huellaRobot(p, e);
  const float lim = ANCHO_LINEA + margen;
  for (uint8_t i = 0; i < 4; i++) {
    if (e[i][0] < lim || e[i][0] > CAMPO_ANCHO - lim) return true;
    if (e[i][1] < lim || e[i][1] > LINEA_RIVAL_Y - ANCHO_LINEA - margen) return true;
  }
  return false;
}

static bool cercaSegH(float x, float y, float yl, float xa, float xb, float t) {
  return fabs(y - yl) <= t && x >= xa - t && x <= xb + t;
}
static bool cercaSegV(float x, float y, float xl, float ya, float yb, float t) {
  return fabs(x - xl) <= t && y >= ya - t && y <= yb + t;
}

bool lineaConocidaCerca(float x, float y, float t) {
  if (cercaSegH(x, y, LINEA_COLONIA_Y, 0, CAMPO_ANCHO, t)) return true;
  for (uint8_t i = 0; i < N_YAC; i++) {
    float xa = YAC_CX[i] - YAC_LADO / 2, xb = YAC_CX[i] + YAC_LADO / 2;
    if (cercaSegH(x, y, YAC_Y0, xa, xb, t) || cercaSegH(x, y, YAC_Y1, xa, xb, t) ||
        cercaSegV(x, y, xa, YAC_Y0, YAC_Y1, t) || cercaSegV(x, y, xb, YAC_Y0, YAC_Y1, t)) return true;
  }
  for (uint8_t z = 0; z < N_ZONAS; z++) {
    float xa = zonaCX(z) - ZONA_LADO / 2, xb = zonaCX(z) + ZONA_LADO / 2;
    if (cercaSegH(x, y, ZONA_Y0, xa, xb, t) || cercaSegH(x, y, ZONA_Y1, xa, xb, t) ||
        cercaSegV(x, y, xa, ZONA_Y0, ZONA_Y1, t) || cercaSegV(x, y, xb, ZONA_Y0, ZONA_Y1, t)) return true;
  }
  return false;
}

bool enZonaConObjetos(float x, float y) {
  for (uint8_t i = 0; i < N_YAC; i++)
    if (puntoEnYacimiento(i, x, y, 1.0f)) return true;
  for (uint8_t z = 0; z < N_ZONAS; z++)
    if (fabs(x - zonaCX(z)) <= ZONA_LADO / 2 + 1 && fabs(y - ZONA_CY) <= ZONA_LADO / 2 + 1) return true;
  return false;
}

bool cercaDeLimite(float x, float y, float d) {
  return x < d || x > CAMPO_ANCHO - d || y < d || y > LINEA_RIVAL_Y - d;
}
