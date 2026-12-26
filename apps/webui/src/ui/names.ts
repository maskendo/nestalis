import { t } from '../i18n';

/** A material's name in the page's language. */
export function materialName(m: string) {
  const names: Record<string, string> = {
    S235: t('Steel S235'),
    S355: t('Steel S355'),
    DC01: t('Cold-rolled steel DC01'),
    'AISI 304': t('Stainless AISI 304'),
    'AISI 316': t('Stainless AISI 316'),
    AlMg3: t('Aluminium AlMg3'),
    'Al 1050': t('Aluminium 1050'),
    Cu: t('Copper'),
    CuZn: t('Brass'),
  };
  return names[m] ?? m;
}
