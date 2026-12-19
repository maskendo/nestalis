# Security

Nestalis reads files from many places (DXF, SVG, images, projects, CNC programs) and talks to machines
over serial ports and the network, so a fault in it can matter.

## Reporting a problem

Please do **not** open a public issue for a security problem (a file that makes Nestalis run code,
write outside where it should, or crash in a way someone could use). Instead, report it privately:

- with GitHub's **private vulnerability reporting**: <https://github.com/maskendo/nestalis/security/advisories/new>, or
- by writing to a maintainer through the contact on the project's page.

Say what it is, which version, and how to repeat it (a file that shows it helps most). You will get an
answer within a week; once it is fixed, the release notes will say so and, if you wish, thank you.

## Supported versions

Fixes go into the newest version. Please check that the problem is still there in it.

## What is already done

Every reader is tested with damaged files (`tests/test_robustness.cpp`), and the engine and the
application are checked with AddressSanitizer and UndefinedBehaviorSanitizer before each release
(see CONTRIBUTING.md). Programs are only sent to a machine when the user asks.
