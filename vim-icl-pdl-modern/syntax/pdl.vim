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

" IEEE 7.7 permits CRLF. A Unix buffer can retain the CR in mixed files.
syntax match tclLineContinue /\\\r$/
let s:ws = '\%(\s\|\\\r\=\n\)'
let s:gap = s:ws . '\+'
" Bracketed script boundaries and grouped vectors also allow plain newlines.
let s:lineBreak = '\\\=\r\=\n'
let s:listSpace = '\%(\s\|' . s:lineBreak . '\)'
let s:space = s:listSpace . '*'
" The Tcl runtime omits substitutions in quotes starting in column one.
" A backslash continuation can put a PDL argument there.
syntax region tclString start=/^"/ skip=/\\\\\|\\"/ end=/"/
      \ contains=@tclSpecialC,@tclVarRefC,tclEmbeddedStatement,@Spell
" Braced data can look like a script, including a leading comment.
syntax keyword tclCommand puts nextgroup=pdlMessage,pdlLiteralContinue
" Each list element is a value, including words such as if or catch.
syntax keyword tclCommand list nextgroup=@pdlOperand skipwhite
syntax match pdlLiteralContinue contained transparent /\%(\s*\\\r\=\n\)\+/
      \ contains=tclLineContinue nextgroup=pdlMessage
syntax keyword tclCommand set nextgroup=pdlSetVariable
execute 'syntax match pdlSetVariable contained transparent /\%#=2' . s:gap
      \ . '\%(::\)\=\h\w*\%(::\h\w*\)*\%((\$\=\w\+)\)\=\%(\s*\\\r\=\n\)*/'
      \ . ' contains=tclVarRef,tclLineContinue nextgroup=pdlMessage'

syntax keyword pdlCommand iPDLLevel iReset iApply iRunLoop iMerge iGetStatus
      \ containedin=tclEmbeddedStatement
" Tcl braces make the message literal. Quoted messages still use Tcl syntax.
syntax keyword pdlCommand iNote iSetFail containedin=tclEmbeddedStatement nextgroup=@pdlText
syntax cluster pdlText contains=pdlMessage,pdlMessageContinue,pdlMessageTag,pdlHashArg,pdlHashGap
" Message tags preserve leading spaces for Tcl strings. Other operands
" already use skipwhite, so they can search directly for the hash.
syntax match pdlHashGap contained transparent /\s\+\ze#/ contains=NONE nextgroup=pdlHashArg
" A message tag introduces a separate argument. Punctuation inside a
" bare word such as -status{foo}bar must not start a braced message.
let s:tag = '\%(comment\|status\)\ze[]}]*\%([;[:space:]]\|\\\=\r\=$\)'
execute 'syntax match pdlMessageTag contained transparent /\%#=1\s*-' . s:tag
      \ . '/ contains=pdlOption nextgroup=@pdlText'
syntax match pdlMessageContinue contained transparent /\s*\\\r\=$/ contains=tclLineContinue
      \ nextgroup=@pdlText skipnl
syntax region pdlMessage contained matchgroup=pdlMessage start=/\s*{/ end=/}/
      \ contains=pdlMessage,pdlMessageEscape
" Leave a retained CR after the backslash to tclLineContinue in defaults.
syntax match pdlMessageEscape contained transparent /\\[^\r]/ contains=NONE
" IEEE 7.6(k): a command spelling in a static target or enum position is a name.
syntax keyword pdlCommand iProcsForModule iRead iWrite
      \ iScan iOverrideScanInterface iClock iClockOverride iTake iRelease iState
      \ iGetReadData iGetMiscompares containedin=tclEmbeddedStatement
      \ nextgroup=@pdlOperand skipwhite
" IEEE 7.9.6–7.9.7 reserve a lone dash for resetting the first argument.
syntax keyword pdlCommand iUseProcNameSpace iPrefix containedin=tclEmbeddedStatement
      \ nextgroup=@pdlPrefixArg skipwhite
syntax cluster pdlPrefixArg contains=@pdlOperand,pdlPrefixReset,pdlPrefixContinue
" Tessent Shell commands and spellings observed in generated PDL.
syntax keyword tclCommand get_icl_scope containedin=tclEmbeddedStatement
      \ nextgroup=@pdlScopeArg skipwhite
syntax cluster pdlScopeArg contains=pdlOption,pdlScopeContinue
syntax keyword pdlCommand iForcePort iComparePort iPulseClock iEvent
      \ containedin=tclEmbeddedStatement nextgroup=@pdlOperand skipwhite
syntax keyword pdlCommand iSuspendPdlRetargeting iResumePdlRetargeting
      \ containedin=tclEmbeddedStatement
syntax cluster pdlTapState contains=pdlConstant,tclString,pdlTapContinue
syntax keyword pdlCommand iGoToTapState containedin=tclEmbeddedStatement nextgroup=@pdlTapState skipwhite
syntax keyword pdlConstant contained IDLE IRPAUSE DRPAUSE
syntax keyword pdlCommand iProc iTopProc containedin=tclEmbeddedStatement nextgroup=pdlDefinition
syntax keyword pdlCommand iCall containedin=tclEmbeddedStatement nextgroup=@pdlProc skipwhite
" Give tclString a chance to match before skipwhite consumes the space
" that Tcl's opening-quote pattern needs. Keep spaces out of name groups.
syntax cluster pdlProc contains=pdlProcedure,pdlProcContinue,pdlGrouped,pdlValue,pdlProcPrefix
" IEEE 7.9.5 uses pairs for defaults. Level 1 can also brace the value.
" Look for the body opener so an omitted argument list in Origen examples
" leaves commands visible.
execute 'syntax match pdlFormals contained transparent /\%#=2' . s:gap . '\ze{/'
      \ . ' contains=tclLineContinue nextgroup=pdlFormalList'
" Match simple pairs directly, including escaped braces and Tcl variable
" references inside quotes. Deeper lists use the recursive pdlMessage.
let s:item = '\_[^{}\\]\|\\\_.'
let s:flat = '{\%(' . s:item . '\|{\%(' . s:item . '\)*}\)*}'
let s:body = '}' . s:ws . '*{'
let s:pairStart = '{' . s:space . '\a\w*' . s:listSpace
" A leading name-value pair identifies a list before inspecting its contents.
let s:firstPair = s:space . s:pairStart
" To distinguish an omitted list from a braced call argument, check for
" the body or another pair across the line break. An open value continues
" unless the line ends a call. pdlMessage balances the actual nested data.
let s:tail = '.*\%(\n[^{;#]*\)\=}' . s:space . '}' . s:space
      \ . '\%(' . s:flat . s:space . '\)*' . s:body
let s:nextPair = '.*}\s*}\s*\r\=\n' . s:space . '{'
let s:nested = s:pairStart . s:space . '{'
      \ . '\%(' . s:tail . '\|' . s:nextPair . '\|\%(.*}\s*}\)\@!\)'
execute 'syntax region pdlFormalList contained transparent matchgroup=pdlFormalBrace'
      \ . ' start=/\%#=2{\ze\%(' . s:firstPair . '\|\%(\_[^{};#"]\|' . s:flat . '\)*'
      \ . '\%(' . s:body . '\|' . s:nested . '\)\)/ end=/}/'
      \ . ' contains=pdlFormal,pdlDefault,tclLineContinue nextgroup=pdlBodyOpen'
unlet s:item s:flat s:body s:nested s:pairStart s:firstPair s:nextPair s:tail
syntax region pdlDefault contained transparent matchgroup=pdlFormalBrace start=/{/ end=/}/
      \ contains=pdlFormal,pdlNumber,tclNumber,tclVarRef,pdlQuotedDefault,tclLineContinue,pdlMessage,pdlMessageEscape
" A quote starts a list element only at a word boundary. The enclosing
" braced argument list makes brackets and dollar signs literal here.
syntax region pdlQuotedDefault contained matchgroup=tclString start=/\%(^\|\s\)\zs"/
      \ skip=/\\\\\|\\"/ end=/"/
" Level 1 can supply a Tcl word instead of a literal formal list.
execute 'syntax match pdlFormals contained transparent /\%#=2' . s:gap . '[$"[]/'
      \ . ' contains=tclVarRef,tclString,tclEmbeddedStatement,tclLineContinue nextgroup=pdlBodyOpen'
" A nested pair here is a default argument, not a braced call value.
syntax match pdlFormal contained transparent /\<[A-Za-z][A-Za-z0-9_.:]*/ contains=pdlName
" The first command inside an iProc body can itself be a comment.
execute 'syntax match pdlBodyOpen contained transparent /\%#=2' . s:ws . '*{' . s:ws . '*\ze#/'
      \ . ' contains=tclLineContinue nextgroup=tclComment'
" A Tcl script starts a fresh command, unlike a braced data argument.
" Match forward from the keyword once, even for long conditions.
syntax keyword tclConditional try catch else finally containedin=tclEmbeddedStatement nextgroup=pdlBodyOpen
syntax keyword tclConditional if elseif containedin=tclEmbeddedStatement nextgroup=pdlCondition
syntax keyword tclRepeat while containedin=tclEmbeddedStatement nextgroup=pdlCondition
syntax keyword tclRepeat foreach containedin=tclEmbeddedStatement nextgroup=pdlTwoArgs
" for takes scripts in positions one, three and four.
syntax keyword tclRepeat for containedin=tclEmbeddedStatement nextgroup=pdlBodyOpen,pdlTwoArgs,pdlForArgs
syntax keyword tclProcCommand proc containedin=tclEmbeddedStatement nextgroup=pdlTwoArgs
syntax keyword tclCommand namespace nextgroup=pdlNamespace
let s:arg = s:gap . '\%({[^{}]*\%({[^{}]*}[^{}]*\)*}\|[^{};[:space:]]\+\)'
" Tk's widget regions would consume the rest of e.g. on error {message options}.
let s:body = '\ze' . s:gap . '{\s*#/ contains=TOP,tcltkWidget,tcltkCommand nextgroup=pdlBodyOpen'
execute 'syntax match pdlCondition contained transparent /\%#=2' . s:arg . '\%(' . s:gap . 'then\)\=' . s:body
execute 'syntax match pdlTwoArgs contained transparent /\%#=2' . repeat(s:arg, 2) . s:body
execute 'syntax match pdlForArgs contained transparent /\%#=2' . repeat(s:arg, 3) . s:body
execute 'syntax match pdlNamespace contained transparent /\%#=2' . s:gap . 'eval' . s:arg . s:body
execute 'syntax match pdlHandler transparent containedin=tclEmbeddedStatement /\%#=2}'
      \ . s:gap . '\%(on\|trap\)' . repeat(s:arg, 2) . s:body
unlet s:arg s:body
" Backslash pairs are literal. Only an unpaired backslash escapes a newline.
let s:commentEnd = ' skip=/\\\@1<!\%(\\\\\)*\\\r\=$/ end=/$/ contains=tclTodo,@Spell'
execute 'syntax region tclComment contained start=/#/' . s:commentEnd
execute 'syntax region tclComment containedin=tclEmbeddedStatement start=/^\s*#/ start=/;\s*#/hs=s+1' . s:commentEnd
" Inside a substitution Tcl must see each opening bracket to pair the closing one.
execute 'syntax region tclComment start=/\%#=1\[\%(\\\[\)\@<!\s*#/hs=s+1' . s:commentEnd
execute 'syntax region tclComment contained containedin=tclEmbeddedStatement start=/\%#=1#\%(\[\s*#\)\@<=/' . s:commentEnd
unlet s:commentEnd
" skipwhite plus skipnl can cross a whitespace-only line. A backslash
" escapes just one newline, so require a word on that next physical line.
for [s:continuation, s:target] in [['pdlProcContinue', 'pdlProc'], ['pdlNameContinue', 'pdlOperand'],
      \ ['pdlPrefixContinue', 'pdlPrefixArg'], ['pdlScopeContinue', 'pdlScopeArg'],
      \ ['pdlAfterContinue', 'pdlAfterArg'], ['pdlModeContinue', 'pdlModeArg'],
      \ ['pdlTapContinue', 'pdlTapState'], ['pdlScanContinue', 'pdlScanData']]
  execute 'syntax match ' . s:continuation . ' contained transparent /\\\r\=\ze\n\s*[^ \t\r]/'
        \ . ' contains=tclLineContinue nextgroup=@' . s:target . ' skipwhite skipnl'
endfor
unlet s:continuation s:target
syntax cluster pdlOperand contains=pdlName,pdlNameContinue,pdlValue,pdlGrouped,pdlHashArg
" IEEE 7.6(k). A hash within a command is data even in column one after continuation.
syntax match pdlHashArg contained transparent /#[A-Za-z0-9_.:-]*/ contains=NONE
      \ nextgroup=@pdlOperand skipwhite
" Match the opener only. The contained region owns the closing delimiter
" and all nested text, then nextgroup resumes the outer argument list.
syntax match pdlGrouped contained transparent /{/ contains=pdlMessage nextgroup=@pdlOperand skipwhite
syntax match pdlGrouped contained transparent /\%#=1\s\="/ contains=tclString nextgroup=@pdlOperand skipwhite
syntax match pdlGrouped contained transparent /\[\ze\s*\%([A-Za-z#]\|\\\=\r\=\n\)/
      \ contains=tclEmbeddedStatement nextgroup=@pdlOperand skipwhite
syntax match pdlValue contained transparent /\%#=1\d\w*/
      \ contains=pdlNumber,tclNumber nextgroup=@pdlOperand skipwhite
" Generated Tessent paths mix static names with scalars, simple array
" references, dictionary lookups and scope queries. Tcl owns each substitution.
syntax cluster pdlSubstitution contains=tclVarRef,tclEmbeddedStatement,tclNumber,pdlNumber
" Keep :: inside $ns::var, but allow a namespace after a closing delimiter.
let s:separator = '\%(\.\|\w\@1<!::\)'
" A procedure may continue with a separator, a static suffix or another substitution.
let s:more = '\%(' . s:separator . '\|\<\|[$[]\@=\)'
let s:variable = '\$\%({[^}]*}\|\%(::\)\=\h\w*\%(::\h\w*\)*\%(([$:A-Za-z0-9_{},.]\+)\)\=\)'
let s:query = '\[' . s:space . '\%(dict' . s:gap . 'get\|get_icl_scope\)\>'
      \ . '\%([^][]\|\\\r\=\n\)*\%(\r\=\n\s*\)*\]'
let s:parts = [s:variable, s:query]
for s:part in s:parts
  execute 'syntax match pdlValue contained transparent /\%#=2' . s:part . s:separator . '\=/'
        \ . ' contains=@pdlSubstitution nextgroup=pdlIndex,@pdlOperand skipwhite'
  execute 'syntax match pdlProcPrefix contained transparent /\%#=2' . s:part . s:more . '/'
        \ . ' contains=@pdlSubstitution nextgroup=@pdlProc'
endfor
" Use the NFA engine for long names and formal lists with repeated alternatives.
execute 'syntax match pdlDefinition contained transparent /\%#=2' . s:ws . '*'
      \ . '[A-Za-z$[]\@=\%([A-Za-z0-9_.:]\|' . join(s:parts, '\|') . '\)\+/'
      \ . ' contains=pdlProcedure,pdlValue,pdlProcPrefix,tclLineContinue nextgroup=pdlFormals,pdlBodyOpen'
" A suffix after a Tcl substitution can start with a digit or underscore.
" Define it after pdlValue so an adjacent digit stays part of the name.
let s:word = '\<\%([A-Za-z]\|[]})]\@1<=[0-9_]\)[A-Za-z0-9_.:]*'
execute 'syntax match pdlProcedure contained /\%#=1' . s:word . '\>/ nextgroup=@pdlOperand skipwhite'
" Use the NFA to avoid retrying the remaining path at every namespace boundary.
execute 'syntax match pdlProcedure contained /\%#=2' . s:word . '\ze[$[]/ nextgroup=@pdlProc'
execute 'syntax match pdlName contained /\%#=1' . s:word . '/ nextgroup=pdlIndex,@pdlOperand skipwhite'
unlet s:parts s:part s:separator s:more s:word s:query s:ws
" A command substitution can end before a suffix, as in [iGetReadData r -hex]x.
let s:wordEnd = '\ze}*\%([];[:space:]]\|\\\=\r\=$\)'
execute 'syntax match pdlPrefixReset contained /\S\@1<!-' . s:wordEnd . '/'
" In get_icl_scope the spelling -iCall is a switch, not a procedure call.
execute 'syntax match pdlOption contained /\S\@1<!-i[Cc]all' . s:wordEnd . '/'
" IEEE 7.7 vector_id has one or two indices. Tcl may escape literal brackets.
let s:index = '\%(\d\+\|0[xX][0-9a-fA-FxX]\+\|0[bB][01xX]\+\|\%(0[bBxX]\)\=' . s:variable . '\)'
let s:range = s:index . '\%(:' . s:index . '\)\='
for [s:open, s:close] in [['\[', '\]'], ['(', ')'], ['\\\[', '\\\=\]']]
  execute 'syntax match pdlIndex contained transparent /\%#=2' . s:open . s:range . s:close . s:wordEnd
        \ . '/ contains=tclNumber,pdlNumber,tclVarRef nextgroup=@pdlOperand skipwhite'
endfor
unlet s:index s:range s:open s:close
syntax keyword pdlConstant STD_1687_2014 containedin=tclEmbeddedStatement
syntax match pdlNumber /\%#=1\<0[xX][0-9a-fA-FxX]\+\>/ containedin=tclEmbeddedStatement
" Tessent port vectors also use z for high impedance.
syntax match pdlNumber /\%#=1\<0[bB][01xXzZ]\+\>/ containedin=tclEmbeddedStatement
" Tessent computes digits with a Tcl variable or a command such as [format ...].
syntax match pdlNumber contained /\%#=1\<0[bBxX]\ze\%(\$\|\[\s*\%(\a\|\\\=\r\=\n\)\)/ nextgroup=tclEmbeddedStatement
" IEEE fractional times and integer times found in vendor patterns.
let s:time = '\d\+\%(\.\d\+\%(e-\d\+\)\=\)\='
let s:unit = '[afpnum]\=s'
execute 'syntax match pdlNumber /\%#=1\<' . s:time . s:unit . '\>/ containedin=tclEmbeddedStatement'
" Scan for a dash once, then let the matching option select its argument.
" Only get_icl_scope accepts -iCall and -icall. Keep the word boundary
" on pdlOption since message tags and scope queries can reach it directly.
syntax match pdlSwitch transparent /\%#=1\ze-\%(i[Cc]all\>\)\@!\a/
      \ nextgroup=pdlOption containedin=tclEmbeddedStatement
let s:option = 'syntax match pdlOption contained /\%#=1\S\@1<!-'
let s:optionEnd = s:wordEnd . '/'
execute s:option . s:tag . '/'
execute s:option . '\%(iProcNameSpace\|ir\|chain\|source\|sck\)' . s:optionEnd
      \ . ' nextgroup=@pdlOperand skipwhite'
let s:options = 'version sync stable capture update broadcast'
      \ . ' together freqMultiplier freqDivider tck time begin end'
      \ . ' bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
let s:tessent = 'end_in_pause persistent skip_model_state_simulation error_on_conflict release not_persistent'
execute s:option . '\%(' . join(split(s:options . ' ' . s:tessent), '\|') . '\)' . s:optionEnd
unlet s:options s:tessent

" Tessent iClockOverride permits a separate unit. As in pdlGrouped, let
" Tcl consume a bracketed or quoted value before looking for the next word.
execute s:option . 'period' . s:optionEnd . ' nextgroup=pdlPeriod'
execute 'syntax match pdlPeriod contained transparent /\%#=2' . s:gap
      \ . '\%(["[]\|\%(' . s:time . '\|{' . s:time . '}\|' . s:variable . '\)' . s:wordEnd . '\)'
      \ . '/ contains=tclNumber,tclVarRef,tclString,tclEmbeddedStatement,tclLineContinue nextgroup=pdlPeriodGap'
execute 'syntax match pdlPeriodGap contained transparent /\%#=2' . s:gap
      \ . '/ contains=tclLineContinue nextgroup=pdlTimeUnit'
execute 'syntax match pdlTimeUnit contained /' . s:unit . s:wordEnd . '/'
unlet s:time s:unit s:variable s:gap

" The Tcl runtime already highlights on and off. Only iWrite adds auto.
execute s:option . 'ignore_when_value_already_present' . s:optionEnd . ' nextgroup=@pdlModeArg skipwhite'
syntax cluster pdlModeArg contains=pdlWriteMode,tclString,pdlModeContinue
execute 'syntax match pdlWriteMode contained /auto' . s:wordEnd . '/'

" Tessent iForcePort and iComparePort accept a state pair or a Tcl list
" of pairs. Leave quoted and computed values to the Tcl runtime.
execute s:option . 'after' . s:optionEnd . ' nextgroup=@pdlAfterArg skipwhite'
syntax cluster pdlAfterArg contains=pdlTransition,pdlTransitionList,tclString,pdlAfterContinue
let s:state = '\%(RESET\|IDLE\|[DI]R\%(SELECT\|CAPTURE\|SHIFT\|EXIT[12]\|PAUSE\|UPDATE\)\)'
let s:pair = s:state . ':' . s:state
execute 'syntax match pdlTransition contained /' . s:pair . s:wordEnd . '/'
execute 'syntax match pdlTransitionList contained transparent /\%#=2{' . s:space . s:pair
      \ . '\%(' . s:listSpace . '\+' . s:pair . '\)*' . s:space . '}' . s:wordEnd
      \ . '/ contains=pdlTransition,tclLineContinue'
unlet s:state s:pair s:listSpace

" Only -si and -so introduce grouped scan data. Leave dynamic values to Tcl.
syntax cluster pdlScanData contains=pdlNumber,tclString,tclEmbeddedStatement,pdlScanContinue
execute s:option . 's[io]' . s:optionEnd . ' nextgroup=@pdlScanData skipwhite'
unlet s:option s:optionEnd s:wordEnd s:tag
" Require one digit after the radix before allowing grouped digits.
let s:scan = s:space . '0\%([bB]' . s:space . '[01xX]\%([01xX \t]\|' . s:lineBreak . '\)*'
      \ . '\|[xX]' . s:space . '[0-9a-fA-FxX]\%([0-9a-fA-FxX \t]\|' . s:lineBreak . '\)*\)'
" Avoid a backtracking record per scan bit, even with regexpengine=1.
execute 'syntax match pdlNumber contained /\%#=2{' . s:scan . '}/'
" An unfinished quoted vector should not turn the next PDL command into text.
execute 'syntax match pdlNumber contained /\%#=2"' . s:scan . '\ze\r\=\n\s*i[A-Z]/'
" Otherwise the existing Tcl string region handles complete quoted vectors.
if get(g:, 'icl_pdl_modern_syntax_groups', 0)
  execute 'syntax match pdlNumber contained /\%#=2"' . s:scan . '"/'
endif
unlet s:space s:scan s:lineBreak
" Scan vectors and literal messages can span arbitrarily many lines.
syntax sync fromstart

highlight default link pdlCommand Statement
highlight default link pdlName Identifier
highlight default link pdlProcedure Function
highlight default link pdlConstant Constant
highlight default link pdlPrefixReset pdlConstant
highlight default link pdlNumber Number
highlight default link pdlTimeUnit pdlNumber
highlight default link pdlWriteMode pdlConstant
highlight default link pdlTransition pdlConstant
highlight default link pdlOption PreProc
highlight default link pdlMessage tclString
highlight default link pdlQuotedDefault tclString
let b:current_syntax = 'pdl'
let &cpo = s:save_cpo
unlet s:save_cpo
