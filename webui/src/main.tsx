import "./styles/app.css";
import { render } from "preact";
import { AppShell } from "./components/AppShell";

const root = document.getElementById("app");
if (root) {
  render(<AppShell />, root);
}
