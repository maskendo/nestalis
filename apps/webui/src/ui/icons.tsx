// The interface's icons (24 × 24, drawn with the current colour).
import type { SVGAttributes } from 'preact';

type P = { size?: number } & SVGAttributes<SVGSVGElement>;
const S = ({ size = 20, children, ...rest }: P & { children: any }) => (
  <svg width={size} height={size} viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" {...rest}>
    {children}
  </svg>
);

export const Logo = ({ size = 28 }: { size?: number }) => (
  <svg width={size} height={size} viewBox="0 0 256 256" aria-hidden="true">
    <path d="M61 8h134l53 53v134l-53 53H61L8 195V61z" fill="#5b6ff0" />
    <path d="M60 60h136v40H100v96H60z" fill="#fff" />
    <rect x="122" y="122" width="74" height="74" rx="12" fill="#e1e1fd" />
    <circle cx="159" cy="159" r="18" fill="#6f7ff2" />
  </svg>
);

export const IconParts = (p: P) => (
  <S {...p}>
    <rect x="3" y="3" width="8" height="8" rx="1" />
    <circle cx="17" cy="7" r="4" />
    <path d="M3 21l4-7 4 7z" />
    <rect x="13" y="13" width="8" height="8" rx="1" />
  </S>
);
export const IconSheet = (p: P) => (
  <S {...p}>
    <rect x="2" y="5" width="20" height="14" rx="2" />
  </S>
);
export const IconNest = (p: P) => (
  <S {...p}>
    <rect x="2" y="5" width="20" height="14" rx="2" />
    <rect x="5" y="8" width="6" height="5" />
    <circle cx="16" cy="11" r="3" />
  </S>
);
export const IconCut = (p: P) => (
  <S {...p}>
    <path d="M4 20L20 4" />
    <path d="M14 4h6v6" />
  </S>
);
export const IconMachine = (p: P) => (
  <S {...p}>
    <rect x="3" y="4" width="18" height="12" rx="2" />
    <path d="M8 20h8M12 16v4" />
  </S>
);
export const IconPlay = ({ size = 18 }: { size?: number }) => (
  <svg width={size} height={size} viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
    <path d="M7 4l13 8-13 8z" />
  </svg>
);
export const IconStop = ({ size = 18 }: { size?: number }) => (
  <svg width={size} height={size} viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
    <rect x="6" y="6" width="12" height="12" rx="2" />
  </svg>
);
export const IconSearch = (p: P) => (
  <S {...p}>
    <circle cx="11" cy="11" r="7" />
    <path d="M20 20l-4-4" />
  </S>
);
export const IconMore = ({ size = 20 }: { size?: number }) => (
  <svg width={size} height={size} viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
    <circle cx="12" cy="5" r="2" />
    <circle cx="12" cy="12" r="2" />
    <circle cx="12" cy="19" r="2" />
  </svg>
);
export const IconFit = (p: P) => (
  <S {...p}>
    <path d="M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5" />
  </S>
);
export const IconTune = (p: P) => (
  <S {...p}>
    <path d="M4 6h10M18 6h2M4 12h4M12 12h8M4 18h12" />
    <circle cx="16" cy="6" r="2" />
    <circle cx="10" cy="12" r="2" />
    <circle cx="18" cy="18" r="2" />
  </S>
);
export const IconPlus = (p: P) => (
  <S {...p}>
    <path d="M12 5v14M5 12h14" />
  </S>
);
export const IconMinus = (p: P) => (
  <S {...p}>
    <path d="M5 12h14" />
  </S>
);
export const IconTrash = (p: P) => (
  <S {...p}>
    <path d="M4 7h16M10 11v6M14 11v6M6 7l1 13h10l1-13M9 7V4h6v3" />
  </S>
);
export const IconUpload = (p: P) => (
  <S {...p}>
    <path d="M12 16V4M7 9l5-5 5 5M4 20h16" />
  </S>
);
export const IconDownload = (p: P) => (
  <S {...p}>
    <path d="M12 4v12M7 11l5 5 5-5M4 20h16" />
  </S>
);
export const IconClose = (p: P) => (
  <S {...p}>
    <path d="M6 6l12 12M18 6L6 18" />
  </S>
);
export const IconChevron = (p: P) => (
  <S {...p}>
    <path d="M9 6l6 6-6 6" />
  </S>
);
export const IconRect = (p: P) => (
  <S {...p}>
    <rect x="4" y="6" width="16" height="12" rx="1" />
  </S>
);
export const IconCircle = (p: P) => (
  <S {...p}>
    <circle cx="12" cy="12" r="8" />
    <circle cx="12" cy="12" r="3" />
  </S>
);

export const IconDraw = (p: P) => (
  <S {...p}>
    <path d="M4 20l1-4L16 5l3 3L8 19zM14 7l3 3" />
  </S>
);
export const IconLibrary = (p: P) => (
  <S {...p}>
    <rect x="3" y="3" width="7" height="7" rx="1.5" />
    <circle cx="17.5" cy="6.5" r="3.5" />
    <path d="M3 21l3.5-7 3.5 7z" />
    <path d="M14 14h7v3h-4v4h-3z" />
  </S>
);
export const IconText = (p: P) => (
  <S {...p}>
    <path d="M5 7V4h14v3M12 4v16M9 20h6" />
  </S>
);
export const IconImage = (p: P) => (
  <S {...p}>
    <rect x="3" y="4" width="18" height="16" rx="2" />
    <circle cx="9" cy="10" r="1.8" />
    <path d="M4 18l5-4 3 2 4-4 5 5" />
  </S>
);
export const IconRuler = (p: P) => (
  <S {...p}>
    <path d="M3 16L16 3l5 5L8 21zM8 11l2 2M11 8l2 2M14 5l2 2" />
  </S>
);
export const IconTag = (p: P) => (
  <S {...p}>
    <path d="M4 5v6l9 9 7-7-9-9H5a1 1 0 00-1 1z" />
    <path d="M8 8.5v.01" />
  </S>
);
export const IconJobs = (p: P) => (
  <S {...p}>
    <path d="M3 7a2 2 0 012-2h4l2 2h8a2 2 0 012 2v8a2 2 0 01-2 2H5a2 2 0 01-2-2z" />
  </S>
);
export const IconKeys = (p: P) => (
  <S {...p}>
    <rect x="2" y="6" width="20" height="12" rx="2" />
    <path d="M6 10h.01M10 10h.01M14 10h.01M18 10h.01M8 14h8" />
  </S>
);
