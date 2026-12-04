"""install-service: a systemd USER unit that runs the daemon from the main checkout, outside agent sandboxes.

Never runs systemctl: the owner runs the printed commands.
"""
from pathlib import Path

from tq_files import write_text_file

UNIT_NAME = "sims2-tq.service"
OWNER_COMMANDS = "systemctl --user daemon-reload && systemctl --user enable --now sims2-tq"
UNIT_TEMPLATE = """[Unit]
Description=Sims2 test queue worker (python3 tools/tq.py daemon, main checkout)
Documentation=file://{main}/docs/sot/test-queue.md

[Service]
Type=simple
WorkingDirectory={main}
{root_line}
{main_line}
ExecStart=/usr/bin/env python3 {script} daemon
Restart=on-failure
RestartSec=5

[Install]
WantedBy=default.target
"""


def quoted(text):
    return '"%s"' % text if " " in text else text


def environment_line(name, value):
    return "Environment=" + quoted("%s=%s" % (name, value))


def render_unit(context):
    """Unit text for this context's main checkout and queue root."""
    main, root = str(context.main), str(context.store.root)
    return UNIT_TEMPLATE.format(main=quoted(main), script=quoted(main + "/tools/tq.py"),
                                root_line=environment_line("TQ_ROOT", root),
                                main_line=environment_line("TQ_MAIN_CHECKOUT", main))


def unit_path(home):
    return Path(home) / ".config" / "systemd" / "user" / UNIT_NAME


def install_service(context, home, write=False, force=False):
    """Report the unit; write it only with `write` (never over an edited file without `force`)."""
    unit = render_unit(context)
    status = write_text_file(unit_path(home), unit, force) if write else "not-written"
    return {"path": str(unit_path(home)), "status": status, "unit": unit, "commands": OWNER_COMMANDS}


def printable(document):
    """Unit text followed by the owner commands as unit-file comments (safe to redirect to a file)."""
    notes = ["", "# Owner commands (not run by tq.py). Stop any nohup daemon first, or the unit will loop:",
             "# %s" % document["commands"]]
    return document["unit"] + "\n".join(notes) + "\n"
