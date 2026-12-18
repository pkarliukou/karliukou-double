<!--===============================================-->
<!--  TM.xsl                                       -->
<!--  An interpreter of the Turing machine.        -->
<!--===============================================-->

<xsl:stylesheet xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
                xmlns:xt="http://www.jclark.com/xt"
                version="1.0">

<!-- TM.xsl
*******************************************************************************
*  Alexandr Korlyukov.                                                        *
*     An interpreter of the Turing machine interprets any concrete            *
*     Turing machine. Initially, the Turing machine is written inside         *
*     an XML-document ( it is the data of this XSLT-program ).                *
*                                                                             *
*     The Instruction has the form                                            *
*     (CurrState   CurrSymb   NextSymb   NextState   Move)                    *
*     The instruction is executed if the machine is in the configuration      *
*     (CurrState   CurrSymb). That is to say, its internal state is           *
*     the CurrState and the symbol scanned under the head is the CurrSymb.    *
*     The execution consists in overwriting the cell's contents under the     *
*     head with the symbol NextSymb, in moving the head from the current cell *
*     to its adjacent neighbor in the direction indicated by the Move and in  *
*     in changing the internal current state with the NextState.              *
*     A program consists of a finite number of the instructions. There exists *
*     at least one instruction with the start state "start". There can be     *
*     instructions with the finish state "stop".                              *
*     The program starts with an instruction with the start state.            *
*     The execution of the program consists in stepwise executing of          *
*     the instructions.                                                       *
*     The input to the TM is a finite array of rightward cells following      *
*     blanks and followed by blanks (denote the blank with B).                *
*     The interpreter does not take care of the tape's borders.               *
*******************************************************************************
-->

<!-- ****************************************************** -->
<!--  The interpreter itself.                               -->
<!-- ****************************************************** -->

<!--=================== The main template. =================-->

<xsl:template match="Go">
	<xsl:call-template name="Go2">
	<xsl:with-param name="TMS">
		<xsl:copy-of select="."/>
	</xsl:with-param>
	</xsl:call-template>

</xsl:template>

<!--===============================================-->
<!--        The head template.                     -->
<!--===============================================-->

<xsl:template name="Go2"> 
<xsl:param name="TMS"/>
<xsl:for-each select="xt:node-set($TMS)/Go">

<xsl:choose>

<xsl:when test="State='stop'">
    <tm>
	<xsl:copy-of select="LeftTape"/>
	<xsl:copy-of select="Symbol"/>
	<xsl:copy-of select="RightTape"/>
    </tm>
</xsl:when>

<xsl:otherwise>
	<xsl:call-template name="Go2">
	<xsl:with-param name="TMS">
	<Go>
	<xsl:copy-of select="Instruction"/>
		<xsl:call-template name="Step">
		<xsl:with-param name="TMS">
		<Go>
			<xsl:copy-of select="Instruction"/>
			<xsl:copy-of select="State"/>
			<xsl:copy-of select="LeftTape"/>
			<xsl:copy-of select="Symbol"/>
			<xsl:copy-of select="RightTape"/>
		</Go>
		</xsl:with-param>
		</xsl:call-template>
	</Go>
	</xsl:with-param>
	</xsl:call-template>
</xsl:otherwise>

</xsl:choose>
</xsl:for-each>
</xsl:template>

<!--===============================================-->
<!--    One step of the Turing machine             -->
<!--===============================================-->

<xsl:template name="Step">
  <xsl:param name="TMS"/>
<xsl:for-each select="xt:node-set($TMS)/Go">

<xsl:choose>

<xsl:when test="Instruction/@CurrState=State">
	<xsl:choose>
	<xsl:when test="Instruction/@CurrSymb=Symbol">
		<xsl:choose>
		<xsl:when test="Instruction/@Movement='right'">
			<State>
				<xsl:value-of select="Instruction/@NextState"/>
			</State>
			<LeftTape>
				<Nod>
				<Cell>
				<xsl:value-of select="Instruction/@NextSymb"/>
				</Cell>
				<xsl:copy-of select="LeftTape/Nod"/>
				</Nod>
			</LeftTape>
			<Symbol>
				<xsl:value-of select="RightTape/Nod/Cell"/>
			</Symbol>
			<RightTape>
				<xsl:copy-of select="RightTape/Nod/Nod"/>
			</RightTape>
		</xsl:when>

		<xsl:when test="Instruction/@Movement='left'">
			<State>
				<xsl:value-of select="Instruction/@NextState"/>
			</State>
			<LeftTape>
				<xsl:copy-of select="LeftTape/Nod/Nod"/>
			</LeftTape>
			<Symbol>
				<xsl:value-of select="LeftTape/Nod/Cell"/>
			</Symbol>
			<RightTape>
				<Nod>
				<Cell>
				<xsl:value-of select="Instruction/@NextSymb"/>
				</Cell>
				<xsl:copy-of select="RightTape/Nod"/>
				</Nod>
			</RightTape>
		</xsl:when>
		</xsl:choose>
	</xsl:when>

	<xsl:otherwise>
		<xsl:call-template name="Step">
		<xsl:with-param name="TMS">
		<Go>
			<xsl:copy-of select="Instruction/Instruction"/>
			<xsl:copy-of select="State"/>
			<xsl:copy-of select="LeftTape"/>
			<xsl:copy-of select="Symbol"/>
			<xsl:copy-of select="RightTape"/>
		</Go>
		</xsl:with-param>
		</xsl:call-template>
	</xsl:otherwise>
	</xsl:choose>
</xsl:when>

<xsl:otherwise>
	<xsl:call-template name="Step">
	<xsl:with-param name="TMS">
	<Go>
		<xsl:copy-of select="Instruction/Instruction"/>
		<xsl:copy-of select="State"/>
		<xsl:copy-of select="LeftTape"/>
		<xsl:copy-of select="Symbol"/>
		<xsl:copy-of select="RightTape"/>
	</Go>
	</xsl:with-param>
	</xsl:call-template>
</xsl:otherwise>

</xsl:choose>
</xsl:for-each>
</xsl:template>

<!-- ****************************************************** -->
<!--                 The end.                               -->
<!-- ****************************************************** -->

</xsl:stylesheet>
