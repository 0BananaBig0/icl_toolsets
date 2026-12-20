" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" Register once without clearing user hooks in the same group.
if exists('s:loaded')
  finish
endif
let s:loaded = 1
augroup vim_icl_pdl_modern
  " Override Vim's builtin *.icl -> Clean association.
  autocmd BufRead,BufNewFile *.icl setlocal filetype=icl
  autocmd BufRead,BufNewFile *.pdl setlocal filetype=pdl
augroup END
