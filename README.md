# README for NetTest

Last updated 2026/12/18  
Copyright (c) 2026 Drew Gislason  
For Ned Version: 2.1  
License: MIT <https://mit-license.org>

## Ned Test Overview

This repository tests the Ned Editor modules. Ned is a text editor that runs in a terminal window like bash or zsh or ssh.

To compile and run the tests, make sure ned and flylibc repos are cloned in the same folder.

```bash
$ mkdir ned_folders
$ cd ned_folders
$ git clone https://github.com/drewagislason/ned.git      # ned editor source code
$ git clone https://github.com/drewagislason/flylibc.git  # extended C library
$ git clone https://github.com/drewagislason/nedtest.git  # this project
$ cd nedtest/test
$ make
$ ./test_all -a   # the -a runs automated test cases only
```

You can also run individual tests.

```
$ pwd
nedtest/test
$ ./test_buffer
```
