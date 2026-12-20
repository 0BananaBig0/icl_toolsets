" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" IEEE 1687-2014 clauses 7-8: extend the editor's Tcl runtime, never ICL syntax.
if exists('b:current_syntax')
  finish
endif
runtime! syntax/tcl.vim
unlet! b:current_syntax
let s:save_cpo = &cpo
set cpo&vim
syntax case match

syntax keyword pdlCommand iPDLLevel iProcsForModule iUseProcNameSpace iPrefix
      \ iReset iRead iWrite iScan iOverrideScanInterface iApply iClock
      \ iClockOverride iRunLoop iMerge iTake iRelease iNote iState
      \ iGetReadData iGetMiscompares iGetStatus iSetFail
      \ containedin=tclEmbeddedStatement
" Tessent Shell commands and spellings observed in generated PDL.
syntax keyword pdlCommand iForcePort iComparePort iPulseClock iSuspendPdlRetargeting
      \ iResumePdlRetargeting iEvent iGoToTapState containedin=tclEmbeddedStatement
syntax keyword pdlCommand iProc iCall iTopProc nextgroup=pdlProcedure skipwhite skipnl
      \ containedin=tclEmbeddedStatement
syntax match pdlProcedure contained /\<[A-Za-z][A-Za-z0-9_.:]*\>/
syntax keyword pdlConstant STD_1687_2014 containedin=tclEmbeddedStatement
syntax match pdlNumber /\<0[xX][0-9a-fA-FxX]\+\>/ containedin=tclEmbeddedStatement
syntax match pdlNumber /\<0[bB][01xX]\+\>/ containedin=tclEmbeddedStatement
" IEEE fractional times and integer times found in vendor patterns.
syntax match pdlNumber /\<\d\+\%(\.\d\+\%(e-\d\+\)\=\)\=[afpnum]\=s\>/ containedin=tclEmbeddedStatement
let s:options = 'version iProcNameSpace sync ir chain stable capture update broadcast'
      \ . ' together source freqMultiplier freqDivider tck sck time begin end comment'
      \ . ' status bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
let s:tessent = 'end_in_pause persistent ignore_when_value_already_present skip_model_state_simulation'
      \ . ' period error_on_conflict after release not_persistent'
execute 'syntax match pdlOption /\%(^\|\s\)\zs-\%(' . join(split(s:options . ' ' . s:tessent), '\|')
      \ . '\)\>/ containedin=tclEmbeddedStatement'
unlet s:options s:tessent

" Only -si and -so introduce grouped scan data. Leave dynamic values to Tcl.
syntax cluster pdlScanData contains=pdlNumber,tclString,pdlScanContinue
syntax match pdlOption /\%(^\|\s\)\zs-s[io]\>/ containedin=tclEmbeddedStatement nextgroup=@pdlScanData skipwhite
syntax match pdlScanContinue contained transparent /\\$/ contains=tclLineContinue nextgroup=@pdlScanData skipwhite skipnl
let s:space = '\%(\_s\|\\\n\)*'
let s:scan = s:space . '0\%([bB]\%(' . s:space . '[01xX]\)\+'
      \ . '\|[xX]\%(' . s:space . '[0-9a-fA-FxX]\)\+\)' . s:space
execute 'syntax match pdlNumber contained /{' . s:scan . '}/'
" An unfinished quoted vector should not turn the next PDL command into text.
execute 'syntax match pdlNumber contained /"' . s:scan . '\ze\n\s*i[A-Z]/'
" Otherwise the existing Tcl string region handles complete quoted vectors.
if get(g:, 'icl_pdl_modern_syntax_groups', 0)
  execute 'syntax match pdlNumber contained /"' . s:scan . '"/'
endif
unlet s:space s:scan
" Recover grouped scan data when scrolling back into a continuation.
syntax sync minlines=50

highlight default link pdlCommand Statement
highlight default link pdlProcedure Function
highlight default link pdlConstant Constant
highlight default link pdlNumber Number
highlight default link pdlOption PreProc
let b:current_syntax = 'pdl'
let &cpo = s:save_cpo
unlet s:save_cpo
