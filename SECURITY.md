# Security

GDLink runs inside the Godot editor and inside games made with it, so we take security problems seriously.

## Reporting a problem

**Please do not open a public issue.** Report privately in one of these ways:

- GitHub: **Security → Report a vulnerability** on this repository (private advisory);
- or e-mail **solventechca@gmail.com** with "GDLink security" in the subject.

Include what you found, how to reproduce it (a small project or scene if possible), the GDLink and Godot versions, and the impact you expect. We will acknowledge your report within 5 working days and keep you informed until it is fixed. We are glad to credit you in the release notes unless you prefer otherwise.

## Supported versions

Security fixes are made for the latest release of GDLink 2.x.

## What GDLink promises

- The editor addon and games made with GDLink make **no outbound network connections**.
- GDLink contains **no licence or activation code**.
- Bricks only read project files (`res://`) and write user data (`user://`) where their fields say so. A path a
  brick loads (a scene, sound, texture, ...) must be a project file, even when it comes from a variable.
- **Save files and variable values never become objects or code.** Text that describes an object is refused.
- **Text in a graph never runs as code.** There is no expression or inline-code brick. The only brick that runs code
  is the GDScript gate, and it can only call a function of a `.gd` file that is already in the project.
- **A variable never chooses what runs:** the GDScript gate's script and function, the Group executor's method and
  the Signal executor's signal cannot be bound to a variable.

## Things to know

- **The GDScript gate runs project code on purpose**, and the Group executor's *Call Method* calls a method by name.
  When a paste or preset contains either, or would add global variables to Project Settings, the editor lists them
  and asks before inserting.
- **Copied and shared brick JSON** is checked for damage (a hash), not for who made it. Bricks GDLink does not know
  are refused.
- **A scene file is still a scene file.** Godot scenes can contain scripts; open projects and scenes from people you
  trust, as with any Godot project.
