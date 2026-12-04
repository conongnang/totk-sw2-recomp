// The About page, a page of the menu mod's own (the Debug tab's last line opens it).

import { Note, Section } from "longshot/ui/kit";
import type { SettingsHostUpscaler } from "longshot/settings-host";
import { t } from "longshot/i18n";
import { CREDITS, MARKS, UPSTREAM } from "./credits.ts";

/** The About page's id. */
export const ABOUT = "@about";

/** About: the version is the banner's; the projects TotK NS2E is a fork of (Longshot, TotK Recomp), the third-party parts
 *  it ships, each with its licence, and the vendor's mark of the upscaler in use (NVIDIA DLSS, AMD FSR, Intel XeSS), only
 *  while it is. */
export function AboutPage({ upscaler }: { upscaler: SettingsHostUpscaler | null }) {
  return (
    <>
      {MARKS.filter((m) => m.upscaler === upscaler).map((m) => (
        <Section key={m.upscaler} title={t("Upscaler")}>
          <Note>{m.line}</Note>
        </Section>
      ))}
      <Section title={t("Based on")}>
        <Note tone="muted">{t("TotK NS2E is a fork of these projects, with thanks to their authors:")}</Note>
        {UPSTREAM.map((u) => (
          <Note key={u.name}>{`${u.name}: ${u.licence}. ${u.url}`}</Note>
        ))}
      </Section>
      <Section title={t("Credits")}>
        <Note tone="muted">{t("TotK NS2E is built with these, each under its own licence:")}</Note>
        {CREDITS.map((c) => (
          <Note key={c.folder}>{`${c.name}: ${c.licence}. ${c.url}`}</Note>
        ))}
      </Section>
    </>
  );
}
