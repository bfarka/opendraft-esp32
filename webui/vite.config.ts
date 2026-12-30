import preact from "@preact/preset-vite";
import { defineConfig } from "vitest/config";
import { mockApiPlugin } from "./mock/apiPlugin";

export default defineConfig({
  plugins: [preact(), mockApiPlugin()],
  build: {
    outDir: "dist",
    sourcemap: false,
    emptyOutDir: true,
  },
  server: {
    port: 5173,
    strictPort: false,
  },
  test: {
    environment: "happy-dom",
    globals: true,
    setupFiles: ["./src/test/setup.ts"],
    include: ["src/**/*.test.{ts,tsx}"],
    coverage: {
      provider: "v8",
      include: ["src/**/*.{ts,tsx}"],
      exclude: ["src/**/*.test.{ts,tsx}", "src/main.tsx", "src/test/**"],
      reporter: ["text", "json-summary"],
      reportsDirectory: "../ci-logs/webui-coverage",
    },
  },
});
