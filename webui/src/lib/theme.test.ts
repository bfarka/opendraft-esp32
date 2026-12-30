import { beforeEach, describe, expect, it } from "vitest";
import { readStoredTheme, setStoredTheme, toggleTheme } from "./theme";

describe("theme helpers", () => {
  beforeEach(() => {
    localStorage.clear();
    document.head.innerHTML = '<meta name="color-scheme" content="dark light">';
    document.documentElement.dataset.theme = "";
  });

  it("defaults to dark theme", () => {
    expect(readStoredTheme()).toBe("dark");
  });

  it("persists and updates meta color-scheme on toggle", () => {
    setStoredTheme("dark");
    expect(document.querySelector('meta[name="color-scheme"]')?.getAttribute("content")).toBe(
      "dark",
    );
    const next = toggleTheme("dark");
    expect(next).toBe("light");
    expect(readStoredTheme()).toBe("light");
    expect(document.documentElement.dataset.theme).toBe("light");
    expect(document.querySelector('meta[name="color-scheme"]')?.getAttribute("content")).toBe(
      "light",
    );
  });
});
