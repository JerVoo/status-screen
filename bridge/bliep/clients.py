"""Client (customer) names for Claude sessions and GitLab projects."""

from __future__ import annotations

import os
from pathlib import PurePosixPath

GENERIC_PROJECTS = {"magento2"}


def _display(slug: str, cfg: dict) -> str:
    """Name from the clients mapping in the config, else the slug with a capital: 'klant-a' -> 'Klant a'."""
    names = {str(k).lower(): str(v) for k, v in (cfg.get("clients", {}).get("names") or {}).items()}
    if slug.lower() in names:
        return names[slug.lower()]
    return slug[:1].upper() + slug[1:]


def from_folder(folder: str, cfg: dict) -> str:
    """~/workspace/<client>/<project> -> client; a folder directly in the workspace is its own client."""
    root = PurePosixPath(os.path.expanduser(cfg.get("clients", {}).get("root") or "~/workspace"))
    path = PurePosixPath(folder.rstrip("/") or "/")
    try:
        parts = path.relative_to(root).parts
    except ValueError:
        parts = ()
    if parts:
        return _display(parts[0], cfg)
    if path.name in GENERIC_PROJECTS and path.parent.name:
        return _display(path.parent.name, cfg)
    return _display(path.name or "claude", cfg)


def from_project_path(path_with_namespace: str, cfg: dict) -> str:
    """GitLab 'group/sub/project' -> the group the project sits in ('sub')."""
    parts = [p for p in path_with_namespace.split("/") if p]
    if len(parts) < 2:
        return _display(parts[0] if parts else "", cfg)
    return _display(parts[-2], cfg)


def label(client: str, project: str) -> str:
    """'Acme' for acme/magento2, 'Acme · zoekdienst' for a project with its own name."""
    name = PurePosixPath(project).name
    if not name or name in GENERIC_PROJECTS or name.lower() == client.lower():
        return client
    return f"{client} · {name}"
