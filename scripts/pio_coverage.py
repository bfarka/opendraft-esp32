Import("env")  # type: ignore[name-defined]  # noqa: F821

env.Append(LINKFLAGS=["--coverage"])  # type: ignore[name-defined]  # noqa: F821
