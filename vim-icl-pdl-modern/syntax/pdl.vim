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

" IEEE 7.6(k). Only the first word of a command is a PDL verb. A Tcl
" substitution may have consumed the opening bracket before this match.
syntax match pdlStart transparent /\%(^\|[;{[]\@<=\)\s*\zei[A-Z]/
      \ nextgroup=pdlCommand containedin=tclEmbeddedStatement
syntax keyword pdlCommand contained iPDLLevel iProcsForModule iUseProcNameSpace iPrefix
      \ iReset iRead iWrite iScan iOverrideScanInterface iApply iClock
      \ iClockOverride iRunLoop iMerge iTake iRelease iNote iState
      \ iGetReadData iGetMiscompares iGetStatus iSetFail
" Tessent Shell commands and spellings observed in generated PDL.
syntax keyword pdlCommand contained iForcePort iComparePort iPulseClock iSuspendPdlRetargeting
      \ iResumePdlRetargeting iEvent iGoToTapState
syntax keyword pdlCommand contained iCall nextgroup=@pdlProcName skipwhite
syntax keyword pdlCommand contained iProc iTopProc nextgroup=@pdlDefinition skipwhite
syntax cluster pdlDefinition contains=pdlDefName,pdlDefContinue
syntax match pdlDefContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlDefinition skipwhite skipnl
syntax cluster pdlProcName contains=pdlProcedure,pdlProcContinue
syntax match pdlProcContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlProcName skipwhite skipnl
" Only carry pending arguments onto a nonblank line. A continuation at
" command start (including after a semicolon or bracket) still expects a verb.
syntax match tclLineContinue /\\\@<!\%(\\\\\)*\\\ze\n\s*\S/
      \ nextgroup=pdlContinuedWord,pdlArgContinue skipwhite skipnl
syntax match pdlArgContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=pdlContinuedWord,pdlArgContinue skipwhite skipnl
syntax match pdlStart transparent /\%(^\|[;{[]\@<=\)\s*\\$/ contains=tclLineContinue
      \ nextgroup=pdlCommand,tclComment skipwhite skipnl containedin=tclEmbeddedStatement
syntax match pdlContinuedWord contained transparent /i[A-Z]\w*/ contains=NONE
syntax match pdlProcedure contained /\<[A-Za-z][A-Za-z0-9_.:]*\>/
" Calls accept braced values. Only declarations introduce a script body.
syntax match pdlDefName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=pdlProcedure nextgroup=@pdlArgs skipwhite
" A braced argument list contains names and optional {name default} pairs.
" Require a separate body opener. Origen's original e22 omits the list.
syntax cluster pdlArgs contains=pdlArgList,pdlListContinue
syntax match pdlListContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlArgs skipwhite skipnl
" A default may itself be braced. Keep scan-only grouped numbers out of defaults.
let s:formal = '{\%(\_[^{}]\|{\_[^{}]*}\)*}'
execute 'syntax match pdlArgList contained transparent /{\%(\_[^{}]\|' . s:formal . '\)*}\ze\%(\s\|\\\n\)*{/'
      \ . ' contains=tclNumber,tclLineContinue,tclString,tclVarRef nextgroup=@pdlBody skipwhite'
unlet s:formal
syntax cluster pdlBody contains=pdlBodyContinue,tclComment
syntax match pdlBodyContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlBody skipwhite skipnl
syntax keyword pdlConstant STD_1687_2014 containedin=tclEmbeddedStatement
syntax match pdlNumber /\<0[xX][0-9a-fA-FxX]\+\>/ containedin=tclEmbeddedStatement,pdlArgList
syntax match pdlNumber /\<0[bB][01xX]\+\>/ containedin=tclEmbeddedStatement,pdlArgList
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
execute 'syntax match pdlNumber contained /"' . s:scan . '"/'
unlet s:space s:scan
" Only an odd run of trailing backslashes continues a comment.
" Override the Tcl runtime only in this buffer, retaining its TODO and spell groups.
syntax region tclComment start=/^\s*#/ skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclTodo,@Spell
syntax region tclComment start=/;\s*#/hs=s+1 skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclTodo,@Spell
syntax region tclComment contained start=/{\s*#/hs=s+1 skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclTodo,@Spell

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
