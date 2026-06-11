import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

export default defineConfig({
  plugins: [react()],
  clearScreen: false,
  server: {
    port: 1420,
    strictPort: true,
    /* Cargo locks .exe under src-tauri/target; watching them causes Node EBUSY on Windows */
    watch: {
      ignored: ["**/src-tauri/**"],
    },
    proxy: {
      "/ws": {
        target: "http://127.0.0.1:8765",
        ws: true,
      },
    },
  },
});
