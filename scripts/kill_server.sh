#!/bin/bash

sudo lsof -i :2053 | rg "server" | sed 's/server  \(.*\) splitdo.*/\1/g' | xargs -I {} kill -9 {}
sudo lsof -i :6684 | rg "server" | sed 's/server  \(.*\) splitdo.*/\1/g' | xargs -I {} kill -9 {}
