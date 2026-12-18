# README for NetTest

Copyright (c) Drew Gislason

## Ned Test Overview

This repository tests the Ned Editor components. Ned is a text editor that runs in a terminal window like bash or zsh or ssh.

To compile and run the tests, make sure ned and flylibc repos are cloned in the same folder.

```bash
$ mkdir ned_folders
$ cd ned_folders
$ git clone https://github.com/drewagislason/ned.git      # ned editor source code
$ git clone https://github.com/drewagislason/flylibc.git  # extended C library
$ git clone https://github.com/drewagislason/nedtest.git  # this project
$ cd nedtest/test
$ make
$ ./test_all.sh
```

You can also run individual tests.